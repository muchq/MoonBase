import Foundation
import Observation

/// How far an on-device transcription has got: first the speech model's
/// download, the first time, then the episode itself. A nil fraction is
/// progress that can't be measured.
public enum TranscribeProgress: Equatable, Sendable {
    case preparing(Double?), transcribing(Double?)

    public var fraction: Double? {
        switch self {
        case .preparing(let fraction), .transcribing(let fraction): fraction
        }
    }

    public var label: String {
        switch self {
        case .preparing: "Downloading speech model…"
        case .transcribing: "Transcribing…"
        }
    }

    public var percent: String? {
        fraction.map { "\(Int(($0 * 100).rounded(.down)))%" }
    }

    /// Speech heard up to `through` seconds of an episode `duration` long.
    public static func heard(through: TimeInterval, of duration: TimeInterval) -> Self {
        guard duration.isFinite, duration > 0, through.isFinite else { return .transcribing(nil) }
        return .transcribing(min(max(through / duration, 0), 1))
    }
}

/// Transcriptions asked for, owned by the app rather than the screen that
/// asked: leaving the transcript doesn't stop one, and coming back finds it.
@MainActor @Observable
public final class Transcriptions {
    /// The latest report of each running transcription, by episode.
    public private(set) var progress: [Int64: TranscribeProgress] = [:]
    private var runs: [Int64: Task<Transcript?, Error>] = [:]
    private let transcripts: Transcripts
    private let transcriber: any Transcriber

    public init(transcripts: Transcripts, transcriber: any Transcriber) {
        self.transcripts = transcripts
        self.transcriber = transcriber
    }

    public func isRunning(_ episodeID: Int64) -> Bool { runs[episodeID] != nil }

    public func run(for episodeID: Int64) -> Task<Transcript?, Error>? { runs[episodeID] }

    /// Starts one, or joins the one already running for the episode.
    public func start(_ episode: Episode, file: URL) -> Task<Transcript?, Error> {
        if let running = runs[episode.id] { return running }
        let id = episode.id, transcripts = transcripts, transcriber = transcriber
        let run = Task {
            // Reports are awaited in order, so the last lands before this clears it.
            defer {
                runs[id] = nil
                progress[id] = nil
            }
            return try await transcripts.transcribe(episode, file: file, with: transcriber) { [weak self] report in
                await self?.report(report, for: id)
            }
        }
        runs[id] = run
        return run
    }

    private func report(_ report: TranscribeProgress, for id: Int64) {
        if runs[id] != nil { progress[id] = report }
    }
}

extension Library {
    /// How solid a folder's tile is, from clear to the system fill.
    public static let folderOpacities: ClosedRange<Double> = 0...1

    public func folderOpacity() throws -> Double {
        try setting(Self.folderOpacityKey).flatMap(Double.init) ?? 1
    }

    public func setFolderOpacity(_ value: Double) throws {
        try setSetting(Self.folderOpacityKey, to: "\(value.clamped(to: Self.folderOpacities))")
    }

    /// Whether deleting a download deletes the episode's stored transcript too.
    public func deletesTranscriptsWithDownloads() throws -> Bool { try setting(Self.transcriptsWithDownloadsKey) == "1" }

    public func setDeletesTranscriptsWithDownloads(_ on: Bool) throws {
        try setSetting(Self.transcriptsWithDownloadsKey, to: on ? "1" : nil)
    }

    private static let folderOpacityKey = "folder_opacity"
    static let transcriptsWithDownloadsKey = "transcripts_with_downloads"
}
