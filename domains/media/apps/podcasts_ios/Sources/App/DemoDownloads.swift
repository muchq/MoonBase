import Foundation
import PodcastKit

/// A transport `Downloads` can be handed to, and hand transfers back to.
@MainActor
protocol AttachedTransport: DownloadTransport {
    func attach(_ downloads: Downloads)
}

extension BackgroundTransport: AttachedTransport {}

/// `-demoDownloads`: a download lands at once, without the network, as a
/// few bytes standing in for the audio. For UI tests.
@MainActor
final class DemoTransport: AttachedTransport {
    private weak var downloads: Downloads?

    func attach(_ downloads: Downloads) { self.downloads = downloads }

    func start(_ episodeID: Int64, from url: URL) {
        let file = URL.temporaryDirectory.appending(path: "demo-download-\(episodeID)-\(UUID().uuidString)")
        Task { @MainActor [weak self] in
            try? Data("demo".utf8).write(to: file)
            try? self?.downloads?.didFinish(episodeID, file: file)
        }
    }

    func cancel(_ episodeID: Int64) {}

    func activeIDs() async -> Set<Int64> { [] }
}

/// `-demoDownloads`: stands in for the speech model, which the simulator
/// may not have, so the same line is heard in every download.
struct DemoTranscriber: Transcriber {
    func cues(for file: URL, progress: @escaping @Sendable (TranscribeProgress) async -> Void) async throws -> [Cue] {
        await progress(.transcribing(0.5))
        try await Task.sleep(for: .milliseconds(500))
        return [Cue(start: 2, end: 8, text: "Dictated on this iPhone for the demo.")]
    }
}
