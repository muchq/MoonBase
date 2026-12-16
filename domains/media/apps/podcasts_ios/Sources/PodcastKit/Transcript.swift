import Foundation

/// One timed line of a transcript.
public struct Cue: Equatable, Hashable, Sendable {
    public var start: TimeInterval
    public var end: TimeInterval
    public var text: String
    public var speaker: String?

    public init(start: TimeInterval, end: TimeInterval, text: String, speaker: String? = nil) {
        self.start = start
        self.end = end
        self.text = text
        self.speaker = speaker
    }
}

public enum TranscriptSource: String, Sendable {
    case publisher
    case onDevice = "on_device"
}

public struct Transcript: Equatable, Sendable {
    public var episodeID: Int64
    public var source: TranscriptSource
    public var cues: [Cue]

    public init(episodeID: Int64, source: TranscriptSource, cues: [Cue]) {
        self.episodeID = episodeID
        self.source = source
        self.cues = cues
    }

    /// The cue playback is in: the last to have started by `time`, so a
    /// gap keeps the previous line. Cues are in start order.
    public func cueIndex(at time: TimeInterval) -> Int? {
        var low = 0, high = cues.count
        while low < high {
            let mid = (low + high) / 2
            if cues[mid].start <= time { low = mid + 1 } else { high = mid }
        }
        return low == 0 ? nil : low - 1
    }
}

public struct TranscriptHit: Equatable, Hashable, Sendable {
    public var episodeID: Int64
    public var podcastID: Int64
    public var episodeTitle: String
    public var podcastTitle: String
    public var start: TimeInterval
    public var text: String
}

/// WebVTT and SubRip, told apart by nothing: both are blocks of a timing
/// line and text, which is all that is read.
public enum TranscriptParser {
    /// Nil for any other format, or a file with no cues.
    public static func cues(from data: Data) -> [Cue]? {
        let text = decode(data).replacingOccurrences(of: "\r\n", with: "\n").replacingOccurrences(of: "\r", with: "\n")
        var cues: [Cue] = [], block: [String] = []
        for line in text.components(separatedBy: "\n") + [""] {
            if line.allSatisfy(\.isWhitespace) {
                if let cue = cue(block) { cues.append(cue) }
                block = []
                continue
            }
            // SRT written without blank lines: a timing line ends the cue
            // before it. In a numbered file, a bare number after that cue's
            // text is the next one's index.
            if timing(line) != nil, let at = block.prefix(2).firstIndex(where: { timing($0) != nil }) {
                if at == 1, block.count > 3, block.last!.allSatisfy(\.isNumber) { block.removeLast() }
                if let cue = cue(block) { cues.append(cue) }
                block = []
            }
            block.append(line)
        }
        return cues.isEmpty ? nil : cues
    }

    /// UTF-16 only with a byte order mark; anything else is read as UTF-8.
    private static func decode(_ data: Data) -> String {
        if data.starts(with: [0xFF, 0xFE]) { return String(data: data.dropFirst(2), encoding: .utf16LittleEndian) ?? "" }
        if data.starts(with: [0xFE, 0xFF]) { return String(data: data.dropFirst(2), encoding: .utf16BigEndian) ?? "" }
        var text = String(decoding: data, as: UTF8.self)
        if text.hasPrefix("\u{FEFF}") { text.removeFirst() }
        return text
    }

    private static func cue(_ lines: [String]) -> Cue? {
        // A cue's timing line follows at most an identifier (VTT) or index (SRT).
        guard let at = lines.prefix(2).firstIndex(where: { $0.contains("-->") }),
              let (start, end) = timing(lines[at]) else { return nil }
        let (body, speaker) = clean(lines[(at + 1)...].joined(separator: " "))
        return body.isEmpty ? nil : Cue(start: start, end: end, text: body, speaker: speaker)
    }

    private static func timing(_ line: String) -> (TimeInterval, TimeInterval)? {
        let sides = line.components(separatedBy: "-->")
        guard sides.count == 2,
              let start = seconds(sides[0].trimmingCharacters(in: .whitespaces)),
              let endField = sides[1].split(whereSeparator: \.isWhitespace).first,
              let end = seconds(String(endField)) else { return nil }
        return (start, end)
    }

    /// `hh:mm:ss.fff` or `mm:ss.fff`; SRT writes the fraction after a comma.
    private static func seconds(_ stamp: String) -> TimeInterval? {
        let parts = stamp.replacingOccurrences(of: ",", with: ".").split(separator: ":")
        guard (2...3).contains(parts.count) else { return nil }
        let numbers = parts.compactMap { $0.allSatisfy { $0.isNumber || $0 == "." } ? Double($0) : nil }
        guard numbers.count == parts.count else { return nil }
        return numbers.reduce(0) { $0 * 60 + $1 }
    }

    private static let speakerTag = try! NSRegularExpression(pattern: #"<v(?:\.[^ >]*)? +([^>]+)>"#)
    /// VTT and SRT tags, timestamps and SSA overrides. Only tags these
    /// formats have: SRT text can hold a bare `a<b`.
    private static let markup = try! NSRegularExpression(pattern:
        #"</?(?:[biuc]|ruby|rt)(?:\.[^\s<>]*)?>|</?(?:v|lang|font)(?:[.\s][^<>]*)?>|<\d[\d:.]*>|\{\\[^}]*\}"#)
    private static let entity = try! NSRegularExpression(pattern: "&(#[0-9]+|#[xX][0-9A-Fa-f]+|[A-Za-z]+);")
    private static let named = ["amp": "&", "lt": "<", "gt": ">", "quot": "\"", "apos": "'", "nbsp": " ", "lrm": "", "rlm": ""]

    /// Tags out, entities decoded, whitespace collapsed. A VTT `<v>` names
    /// the speaker, unless the cue has several.
    private static func clean(_ raw: String) -> (String, String?) {
        let whole = NSRange(raw.startIndex..., in: raw)
        let speakers = Set(speakerTag.matches(in: raw, range: whole).compactMap { Range($0.range(at: 1), in: raw) }
            .map { decodeEntities(raw[$0].trimmingCharacters(in: .whitespaces)) })
        let text = decodeEntities(markup.stringByReplacingMatches(in: raw, range: whole, withTemplate: ""))
        return (text.split(whereSeparator: \.isWhitespace).joined(separator: " "), speakers.count == 1 ? speakers.first : nil)
    }

    /// One pass, so `&amp;lt;` is `&lt;`. Unknown entities stay as written.
    private static func decodeEntities<S: StringProtocol>(_ text: S) -> String {
        let text = String(text)
        var out = "", rest = text.startIndex
        for match in entity.matches(in: text, range: NSRange(text.startIndex..., in: text)) {
            let range = Range(match.range, in: text)!, name = text[Range(match.range(at: 1), in: text)!]
            out += text[rest..<range.lowerBound]
            out += character(name) ?? String(text[range])
            rest = range.upperBound
        }
        return out + text[rest...]
    }

    private static func character(_ name: Substring) -> String? {
        guard name.hasPrefix("#") else { return named[String(name)] }
        let hex = name.dropFirst().first.map { $0 == "x" || $0 == "X" } ?? false
        return UInt32(hex ? name.dropFirst(2) : name.dropFirst(), radix: hex ? 16 : 10)
            .flatMap(Unicode.Scalar.init)
            .flatMap { $0.properties.generalCategory == .control ? nil : String(Character($0)) }
    }
}

/// Fetches a published transcript. Storing it is the caller's.
public struct TranscriptFetcher: Sendable {
    private let client: HTTPClient

    /// Declared types worth trying, best first. The file's content still
    /// decides how it is read.
    static let readable = ["text/vtt", "application/x-subrip", "application/srt", "text/srt"]

    public init(client: HTTPClient) { self.client = client }

    /// The first readable link's cues. A link that fails or does not parse
    /// gives way to the next.
    /// Throws a transport failure when no link worked, since offline is not
    /// the same as having no transcript.
    public func fetch(_ transcripts: [TranscriptLink]) async throws -> [Cue]? {
        let rank = { (link: TranscriptLink) in
            link.type.split(separator: ";").first
                .flatMap { Self.readable.firstIndex(of: $0.trimmingCharacters(in: .whitespaces).lowercased()) }
        }
        let links = transcripts.enumerated()
            .compactMap { offset, link in rank(link).map { (rank: $0, offset: offset, link: link) } }
            .sorted { ($0.rank, $0.offset) < ($1.rank, $1.offset) }
            .map(\.link)
        var failure: Error?
        for link in links {
            try Task.checkCancellation()
            let response: HTTPResponse
            do { response = try await client.send(HTTPRequest(url: link.url, headers: [:])) } catch {
                failure = error
                continue
            }
            guard (200..<300).contains(response.status), let cues = TranscriptParser.cues(from: response.body) else { continue }
            return cues
        }
        if let failure { throw failure }
        return nil
    }
}

/// Speech to cues, from an audio file on the device.
public protocol Transcriber: Sendable {
    func cues(for file: URL) async throws -> [Cue]
}

/// What the app opens: the publisher's transcript, stored once fetched,
/// else one made on the device. The publisher's always wins.
public struct Transcripts: Sendable {
    private let library: Library
    private let fetcher: TranscriptFetcher

    public init(library: Library, client: HTTPClient) {
        self.library = library
        fetcher = TranscriptFetcher(client: client)
    }

    /// Links come from the library, not `episode`, which can predate the
    /// refresh that added them. An on-device transcript opens offline, and
    /// gives way once the publisher's can be fetched. One that heard nothing
    /// opens as none.
    public func load(_ episode: Episode) async throws -> Transcript? {
        let stored = try library.transcript(episodeID: episode.id).flatMap { $0.cues.isEmpty ? nil : $0 }
        if stored?.source == .publisher { return stored }
        let cues: [Cue]?
        do {
            cues = try await fetcher.fetch(links(episode))
        } catch let error where stored != nil && !(error is CancellationError) {
            return stored
        }
        guard let cues else { return stored }
        try library.saveTranscript(cues, episodeID: episode.id, source: .publisher)
        return try library.transcript(episodeID: episode.id)
    }

    private func links(_ episode: Episode) throws -> [TranscriptLink] {
        try library.episode(id: episode.id)?.transcripts ?? episode.transcripts
    }

    /// Ahead of opening, so downloaded episodes have theirs offline. An
    /// episode that fails is tried again next time; being offline stops
    /// the lot.
    public func prefetch(_ episodes: [Episode]) async throws {
        for episode in episodes {
            do {
                guard try library.transcriptSource(episodeID: episode.id) != .publisher else { continue }
                _ = try await load(episode)
            } catch let error as URLError where error.code == .notConnectedToInternet {
                throw error
            } catch is CancellationError {
                throw CancellationError()
            } catch {}
        }
    }

    /// Downloaded episodes the publisher has no transcript for, transcribed
    /// on the device one at a time, in the order given. Episodes without a
    /// file are skipped. One whose publisher can't be reached waits, since
    /// theirs would replace this; one that fails is tried again next time.
    public func transcribe(_ episodes: [Episode], files: (Episode) -> URL?, with transcriber: some Transcriber) async throws {
        for episode in episodes {
            try Task.checkCancellation()
            guard let file = files(episode), try library.transcriptSource(episodeID: episode.id) == nil else { continue }
            let published: [Cue]?
            do { published = try await fetcher.fetch(links(episode)) } catch is CancellationError { throw CancellationError() } catch {
                continue
            }
            if let published {
                try library.saveTranscript(published, episodeID: episode.id, source: .publisher)
                continue
            }
            let heard: [Cue]
            do { heard = try await transcriber.cues(for: file) } catch is CancellationError { throw CancellationError() } catch {
                continue
            }
            try library.saveTranscript(heard, episodeID: episode.id, source: .onDevice)
        }
    }
}
