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

    /// This report as shown after `previous`: within a stage the share only
    /// grows, and preparing never follows transcribing.
    public func after(_ previous: Self?) -> Self {
        switch (previous, self) {
        case (.transcribing?, .preparing): previous!
        case (.preparing(let old)?, .preparing(let new)), (.transcribing(let old)?, .transcribing(let new)):
            if let old, new.map({ $0 < old }) ?? true { previous! } else { self }
        default: self
        }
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
            return try await transcripts.transcribe(episode, file: file, with: transcriber) { report in
                await self.report(report, for: id)
            }
        }
        runs[id] = run
        return run
    }

    /// Downloads waiting to be transcribed on their own, next first.
    public private(set) var queued: [Int64] = []
    /// While true, e.g. in Low Power Mode, the queue starts nothing.
    public var isPaused: () -> Bool = { false }
    private var files: [Int64: URL] = [:]
    private var draining: Task<Transcript?, Error>?

    /// Transcribes it after the rest of the queue, if it still qualifies
    /// when its turn comes.
    public func enqueue(_ episode: Episode, file: URL) {
        if files[episode.id] == nil { queued.append(episode.id) }
        files[episode.id] = file
        resume()
    }

    /// Starts the next one, unless one is running or the queue is paused.
    public func resume() {
        guard draining == nil, !isPaused() else { return }
        while !queued.isEmpty {
            let id = queued.removeFirst()
            guard let file = files.removeValue(forKey: id),
                  (try? transcripts.wantsAutoTranscription(episodeID: id)) == true,
                  let episode = try? transcripts.episode(id: id) else { continue }
            let run = start(episode, file: file)
            draining = run
            Task {
                _ = try? await run.value
                draining = nil
                resume()
            }
            return
        }
    }

    private func report(_ report: TranscribeProgress, for id: Int64) {
        if runs[id] != nil { progress[id] = report.after(progress[id]) }
    }
}
