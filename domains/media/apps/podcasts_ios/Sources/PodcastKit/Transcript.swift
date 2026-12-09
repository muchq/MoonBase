import Foundation

/// One timed line of a transcript.
public struct Cue: Equatable, Hashable, Sendable {
    public var start: TimeInterval
    public var end: TimeInterval
    public var text: String
    public var speaker: String?

    public init(start: TimeInterval, end: TimeInterval, text: String, speaker: String?) {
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
}

public struct TranscriptHit: Equatable, Hashable, Sendable {
    public var episodeID: Int64
    public var start: TimeInterval
    public var text: String
}

/// WebVTT and SubRip, told apart by nothing: both are blocks of a timing
/// line and text, which is all that is read.
public enum TranscriptParser {
    /// Nil for any other format, or a file with no cues.
    public static func cues(from data: Data) -> [Cue]? {
        var text = String(decoding: data, as: UTF8.self)
        if text.hasPrefix("\u{FEFF}") { text.removeFirst() }
        text = text.replacingOccurrences(of: "\r\n", with: "\n").replacingOccurrences(of: "\r", with: "\n")
        var cues: [Cue] = []
        for block in text.components(separatedBy: "\n\n") {
            let lines = block.split(separator: "\n").map(String.init)
            // A cue's timing line follows at most an identifier (VTT) or index (SRT).
            guard let at = lines.prefix(2).firstIndex(where: { $0.contains("-->") }),
                  let (start, end) = timing(lines[at]) else { continue }
            let (body, speaker) = clean(lines[(at + 1)...].joined(separator: " "))
            if !body.isEmpty { cues.append(Cue(start: start, end: end, text: body, speaker: speaker)) }
        }
        return cues.isEmpty ? nil : cues
    }

    private static func timing(_ line: String) -> (TimeInterval, TimeInterval)? {
        let sides = line.components(separatedBy: "-->")
        guard sides.count == 2,
              let start = seconds(sides[0].trimmingCharacters(in: .whitespaces)),
              let endField = sides[1].split(separator: " ").first,
              let end = seconds(String(endField)) else { return nil }
        return (start, end)
    }

    /// `hh:mm:ss.fff` or `mm:ss.fff`; SRT writes the fraction after a comma.
    private static func seconds(_ stamp: String) -> TimeInterval? {
        let parts = stamp.replacingOccurrences(of: ",", with: ".").split(separator: ":")
        guard (2...3).contains(parts.count) else { return nil }
        let numbers = parts.compactMap { Double($0) }
        guard numbers.count == parts.count else { return nil }
        return numbers.reduce(0) { $0 * 60 + $1 }
    }

    private static let speakerTag = try! NSRegularExpression(pattern: #"<v(?:\.[^ >]*)? +([^>]+)>"#)
    private static let markup = try! NSRegularExpression(pattern: #"<[^>]*>|\{\\[^}]*\}"#)
    private static let entities = ["&amp;": "&", "&lt;": "<", "&gt;": ">", "&quot;": "\"", "&#39;": "'",
                                   "&apos;": "'", "&nbsp;": " ", "&lrm;": "", "&rlm;": ""]

    /// Tags out, entities decoded, whitespace collapsed; a VTT `<v>` names the speaker.
    private static func clean(_ raw: String) -> (String, String?) {
        let whole = NSRange(raw.startIndex..., in: raw)
        let speaker = speakerTag.firstMatch(in: raw, range: whole).flatMap { Range($0.range(at: 1), in: raw) }
            .map { raw[$0].trimmingCharacters(in: .whitespaces) }
        var text = markup.stringByReplacingMatches(in: raw, range: whole, withTemplate: "")
        for (entity, character) in entities { text = text.replacingOccurrences(of: entity, with: character) }
        return (text.split(whereSeparator: \.isWhitespace).joined(separator: " "), speaker)
    }
}

extension Library {
    /// Replaces whatever the episode had.
    public func saveTranscript(_ cues: [Cue], episodeID: Int64, source: TranscriptSource, at now: Date) throws {
        try db.transaction {
            try db.run("DELETE FROM transcript WHERE episode_id = ?", [.int(episodeID)])
            try db.run("INSERT INTO transcript(episode_id, source, created_at) VALUES (?, ?, ?)",
                       [.int(episodeID), .text(source.rawValue), .double(now.timeIntervalSince1970)])
            for cue in cues {
                try db.run("INSERT INTO cue(episode_id, start, end, speaker, text) VALUES (?, ?, ?, ?, ?)",
                           [.int(episodeID), .double(cue.start), .double(cue.end),
                            cue.speaker.map(SQLValue.text) ?? .null, .text(cue.text)])
            }
        }
    }

    public func transcript(episodeID: Int64) throws -> Transcript? {
        try db.transaction {
            guard let row = try db.query("SELECT source FROM transcript WHERE episode_id = ?", [.int(episodeID)]).first,
                  let source = row.string("source").flatMap(TranscriptSource.init) else { return nil }
            let cues = try db.query("SELECT * FROM cue WHERE episode_id = ? ORDER BY start, id", [.int(episodeID)]).map {
                Cue(start: $0.double("start") ?? 0, end: $0.double("end") ?? 0,
                    text: $0.string("text") ?? "", speaker: $0.string("speaker"))
            }
            return Transcript(episodeID: episodeID, source: source, cues: cues)
        }
    }

    /// Every word must appear, the last as a prefix, so results narrow as
    /// someone types. Best matches first.
    public func searchTranscripts(_ query: String, limit: Int = 50) throws -> [TranscriptHit] {
        guard let match = Self.matchExpression(query) else { return [] }
        return try db.query("""
            SELECT cue.episode_id, cue.start, cue.text FROM cue_text JOIN cue ON cue.id = cue_text.rowid
            WHERE cue_text MATCH ? ORDER BY rank LIMIT ?
            """, [.text(match), .int(Int64(limit))]).map {
            TranscriptHit(episodeID: $0.int("episode_id") ?? 0, start: $0.double("start") ?? 0, text: $0.string("text") ?? "")
        }
    }

    /// Each word quoted, so FTS5 operators and punctuation in a query are
    /// only text. Nil when nothing searchable is left.
    static func matchExpression(_ query: String) -> String? {
        let words = query.split(whereSeparator: \.isWhitespace)
            .map { $0.replacingOccurrences(of: "\"", with: "") }
            .filter { $0.contains { $0.isLetter || $0.isNumber } }
        guard !words.isEmpty else { return nil }
        return words.map { "\"\($0)\"" }.joined(separator: " ") + "*"
    }
}

/// Fetches an episode's published transcript.
public struct TranscriptFetcher: Sendable {
    private let library: Library
    private let client: HTTPClient
    private let now: @Sendable () -> Date

    /// Declared types worth trying, best first. The file's content still
    /// decides how it is read.
    static let readable = ["text/vtt", "application/x-subrip", "application/srt", "text/srt"]

    public init(library: Library, client: HTTPClient, now: @escaping @Sendable () -> Date = Date.init) {
        self.library = library
        self.client = client
        self.now = now
    }

    /// Whether a transcript was stored. A link that fails or does not parse
    /// gives way to the next.
    public func fetch(_ episode: Episode) async throws -> Bool {
        let rank = { (link: TranscriptLink) in
            Self.readable.firstIndex(of: link.type.split(separator: ";")[0].trimmingCharacters(in: .whitespaces).lowercased())
        }
        let links = episode.transcripts.enumerated()
            .compactMap { offset, link in rank(link).map { (rank: $0, offset: offset, link: link) } }
            .sorted { ($0.rank, $0.offset) < ($1.rank, $1.offset) }
            .map(\.link)
        for link in links {
            guard let response = try? await client.send(HTTPRequest(url: link.url, headers: [:])),
                  (200..<300).contains(response.status),
                  let cues = TranscriptParser.cues(from: response.body) else { continue }
            try library.saveTranscript(cues, episodeID: episode.id, source: .publisher, at: now())
            return true
        }
        return false
    }
}
