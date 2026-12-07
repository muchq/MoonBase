import Foundation
import Observation
import PodcastKit

/// The app's state and the one path every UI and remote-control action takes,
/// so Now Playing stays in step with the player.
@MainActor
@Observable
final class AppModel {
    let library: Library
    let player: Player
    private(set) var podcasts: [Podcast] = []
    private(set) var isRefreshing = false
    /// Bumped after every library write; views that read the library key off it.
    private(set) var revision = 0
    var errorMessage: String?

    @ObservationIgnored private let refresher: Refresher
    @ObservationIgnored private let engine = AVEngine()
    @ObservationIgnored private var nowPlaying: NowPlaying?

    init() {
        let directory = URL.applicationSupportDirectory
        do {
            try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
            library = try Library(database: Database(path: directory.appending(path: "library.sqlite").path))
        } catch {
            fatalError("Cannot open the library: \(error)")
        }
        player = Player(library: library, engine: engine)
        refresher = Refresher(library: library, client: URLSessionClient())
        // AVEngine delivers both on the main queue.
        engine.onTick = { [weak self] in MainActor.assumeIsolated { self?.tick() } }
        engine.onFinish = { [weak self] in MainActor.assumeIsolated { self?.didFinish() } }
        nowPlaying = NowPlaying(model: self)
        reload()
    }

    // MARK: library

    func reload() {
        podcasts = (try? library.podcasts()) ?? []
        revision += 1
    }

    func episodes(of podcast: Podcast) -> [Episode] {
        (try? library.episodes(podcastID: podcast.id)) ?? []
    }

    func subscribe(to text: String) async -> Bool {
        guard let url = URL(string: text.trimmingCharacters(in: .whitespacesAndNewlines)),
              url.scheme == "https" || url.scheme == "http" else {
            errorMessage = "That isn't a feed URL."
            return false
        }
        do {
            _ = try await refresher.subscribe(feedURL: url)
            reload()
            return true
        } catch {
            errorMessage = "Couldn't load that feed: \(error.localizedDescription)"
            return false
        }
    }

    func importOPML(from file: URL) async {
        let scoped = file.startAccessingSecurityScopedResource()
        defer { if scoped { file.stopAccessingSecurityScopedResource() } }
        do {
            let data = try Data(contentsOf: file)
            isRefreshing = true
            let report = try await refresher.importOPML(data)
            isRefreshing = false
            reload()
            if !report.failed.isEmpty {
                errorMessage = "\(report.failed.count) feeds didn't load. They're kept and will retry on the next refresh."
            }
        } catch {
            isRefreshing = false
            errorMessage = "Couldn't import that file: \(error.localizedDescription)"
        }
    }

    func refreshAll() async {
        guard !isRefreshing else { return }
        isRefreshing = true
        _ = await refresher.refreshAll()
        isRefreshing = false
        reload()
    }

    func unsubscribe(_ podcast: Podcast) {
        if player.current?.podcastID == podcast.id { player.pause() }
        try? library.remove(podcastID: podcast.id)
        reload()
    }

    func setPlayed(_ played: Bool, _ episode: Episode) {
        try? library.setPlayed(at: played ? Date() : nil, episodeID: episode.id)
        revision += 1
    }

    func podcast(id: Int64) -> Podcast? { podcasts.first { $0.id == id } }

    // MARK: playback

    func play(_ episode: Episode) {
        do {
            try AudioSession.activate()
            try player.play(episode)
        } catch {
            errorMessage = "Couldn't play: \(error.localizedDescription)"
        }
        changed()
    }

    func togglePlayPause() {
        if !player.isPlaying { try? AudioSession.activate() }
        player.togglePlayPause()
        changed()
    }

    func pause() {
        player.pause()
        changed()
    }

    func skip(by seconds: TimeInterval) {
        player.skip(by: seconds)
        changed()
    }

    func seek(to position: TimeInterval) {
        player.seek(to: position)
        changed()
    }

    func cycleSpeed() {
        player.setSpeed(PlaybackRules.nextSpeed(after: player.speed))
        changed()
    }

    func saveProgress() {
        player.tick()
    }

    private func tick() {
        let wasPlayed = player.current?.isPlayed
        player.tick()
        if player.current?.isPlayed != wasPlayed { revision += 1 }
        nowPlaying?.update()
    }

    private func didFinish() {
        player.didFinish()
        changed()
    }

    private func changed() {
        revision += 1
        nowPlaying?.update()
    }
}
