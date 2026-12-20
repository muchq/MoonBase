import AVFoundation
import MediaPlayer
import Observation
import PodcastKit
import UIKit

@MainActor @Observable
final class MusicPlayer {
    let source: any MusicSource
    private let demo: Bool
    private let episodes: Player
    @ObservationIgnored var continueQueue: (() -> Bool)?
    private let library: Library
    @ObservationIgnored private var pendingQueue: MusicQueue?
    @ObservationIgnored private var pendingSeek: Double?
    @ObservationIgnored private var progressObserver: Any?
    @ObservationIgnored private var forcePending = false
    private(set) var catalog: MusicCatalog?
    private(set) var access = MPMediaLibraryAuthorizationStatus.notDetermined
    private(set) var loading = false
    private(set) var readFailed = false
    private(set) var queue = MusicQueue() {
        didSet { if oldValue != queue { library.saveMusicQueue(queue) } }
    }
    private(set) var playing = false
    private(set) var artwork: UIImage?
    var problem: String?
    var current: Song? { queue.current.flatMap { catalog?.song(id: $0) } }
    var position: Double {
        if let pendingSeek { return pendingSeek }
        let time = player.currentTime().seconds
        return time.isFinite ? max(0, time) : 0
    }
    @ObservationIgnored var beforePlay: (() -> Void)?
    @ObservationIgnored var changed: (() -> Void)?
    @ObservationIgnored private let player = AVPlayer()
    @ObservationIgnored private var watchers: [NSObjectProtocol] = []
    @ObservationIgnored private var status: NSKeyValueObservation?
    @ObservationIgnored private var coverTask: Task<Void, Never>?
    @ObservationIgnored private var refreshTask: Task<Void, Never>?
    @ObservationIgnored private var resumeAfterCall = false
    @ObservationIgnored private var libraryAccess = MusicAccess()

    init(demo: Bool, library: Library, episodes: Player) {
        self.episodes = episodes
        self.library = library
        self.demo = demo
        source = demo ? DemoMusic() : DeviceMusic()
    }

    func restoreIfNeeded() {
        pendingQueue = library.savedMusicQueue()
        // Warm a previously used index even when the user starts on Podcasts.
        if pendingQueue != nil || episodes.hasQueuedSongs ||
            (try? library.tabs().contains(.music)) == true || (try? library.setting("music_opened")) == "1" {
            prepare()
        }
    }

    /// Enabling the tab can warm an authorized library without prompting.
    func prepare() {
        guard catalog == nil, !loading else { return }
        refresh()
    }

    func yieldToPodcast() {
        // A slow first scan must never take over after a new podcast starts.
        if pendingQueue != nil || current != nil { stop() }
    }

    func saveProgress() {
        guard let song = current else { return }
        library.saveMusicPosition(position, songID: song.id)
    }

    func rescan() async {
        refresh(force: true)
        await refreshTask?.value
    }

    func refresh(ifOpened: Bool = false, force: Bool = false) {
        if ifOpened && !libraryAccess.opened { return }
        forcePending = forcePending || force
        refreshTask?.cancel()
        access = demo ? .authorized : MPMediaLibrary.authorizationStatus()
        let observation = libraryAccess.checked(authorized: access == .authorized)
        if !demo {
            switch observation {
            case .begin: MPMediaLibrary.default().beginGeneratingLibraryChangeNotifications()
            case .end: MPMediaLibrary.default().endGeneratingLibraryChangeNotifications()
            case .none: break
            }
        }
        readFailed = false
        guard access == .authorized else {
            loading = false
            yieldToPodcast()
            try? library.setSetting("music_opened", to: nil)
            Task { await source.discard() }
            // An unreadable library cannot confirm that queued songs were deleted.
            catalog = nil
            return
        }
        if observation == .begin { try? library.setSetting("music_opened", to: "1") }
        loading = true
        refreshTask = Task {
            if forcePending { try? await Task.sleep(for: .milliseconds(250)) }
            guard !Task.isCancelled else { return }
            defer { if !Task.isCancelled { loading = false } }
            do {
                let result = try await source.read(force: forcePending)
                guard !Task.isCancelled else { return }
                forcePending = false
                if let song = current, result.song(id: song.id)?.url != song.url { stop() }
                catalog = result
                let available = Set(result.byID.keys)
                if var saved = pendingQueue {
                    pendingQueue = nil
                    saved.retainAvailable(available)
                    queue = saved
                    if let song = current {
                        if !episodes.pending.isEmpty { shareUpcoming() }
                        load(restoring: library.musicPosition(for: song))
                    } else {
                        library.saveMusicQueue(MusicQueue())
                    }
                } else {
                    queue.retainAvailable(available)
                }
                changed?()
            } catch {
                if !Task.isCancelled { readFailed = true }
            }
        }
    }

    func request() async {
        _ = await MPMediaLibrary.requestAuthorization()
        refresh()
    }

    func play(_ songs: [Song], at index: Int = 0, shuffled: Bool = false) {
        guard songs.indices.contains(index) else { return }
        let ids = songs.map(\.id)
        queue.start(shuffled ? ids.shuffled() : ids, at: index)
        if !episodes.pending.isEmpty { shareUpcoming() }
        load()
    }

    /// Preserve the current song and history when the queue becomes mixed.
    func shareUpcoming() {
        guard current != nil else { return }
        let tail = Array(queue.upcoming)
        if !tail.isEmpty {
            episodes.enqueueSongs(tail, next: true)
            queue.keepThroughCurrent()
        }
        queue.repeatMode = .off
    }

    func enqueue(_ songs: [Song], next: Bool) {
        let ids = songs.map(\.id)
        if current != nil && episodes.pending.isEmpty {
            queue.enqueue(contentsOf: ids, next: next)
        } else {
            episodes.enqueueSongs(ids, next: next)
        }
    }

    func clearUpcoming() {
        // A library scan may still be restoring the previous session.
        if var saved = pendingQueue {
            saved.keepThroughCurrent()
            pendingQueue = saved
            library.saveMusicQueue(saved)
        }
        queue.keepThroughCurrent()
    }

    func remove(_ index: Int) { queue.remove(at: index) }
    func select(_ index: Int) {
        queue.select(index)
        if !episodes.pending.isEmpty { shareUpcoming() }
        load()
    }

    func cycleRepeat() {
        switch queue.repeatMode {
        case .off: queue.repeatMode = .all
        case .all: queue.repeatMode = .one
        case .one: queue.repeatMode = .off
        }
    }

    func previous() {
        if position > 3 || queue.index == 0 { seek(0) }
        else { select(queue.index - 1) }
    }

    func next(automatic: Bool = false) {
        if sleepExpired() || (automatic && !playing) { return }
        if queue.advance(automatic: automatic) { load() }
        else if continueQueue?() == true { return }
        else { pause(); seek(0) }
    }

    private func sleepExpired() -> Bool {
        guard episodes.sleepRemaining == 0 else { return false }
        episodes.cancelSleepTimer()
        pause()
        return true
    }

    private func clearItem() {
        if let progressObserver { player.removeTimeObserver(progressObserver) }
        progressObserver = nil
        pendingSeek = nil
        status = nil
        coverTask?.cancel()
        artwork = nil
        for token in watchers { NotificationCenter.default.removeObserver(token) }
        watchers.removeAll()
        player.replaceCurrentItem(with: nil)
        playing = false
        resumeAfterCall = false
    }

    func stop() {
        if pendingQueue != nil {
            pendingQueue = nil
            library.saveMusicQueue(MusicQueue())
        }
        clearItem()
        queue = MusicQueue()
        changed?()
    }

    private func load(restoring seconds: Double? = nil) {
        clearItem()
        guard let song = current else { stop(); return }
        problem = nil
        let item = AVPlayerItem(url: song.url)
        for name in [AVPlayerItem.didPlayToEndTimeNotification, AVPlayerItem.failedToPlayToEndTimeNotification] {
            watchers.append(NotificationCenter.default.addObserver(forName: name, object: item, queue: .main) {
                [weak self, weak item] note in
                MainActor.assumeIsolated {
                    guard let self, let item, self.player.currentItem === item else { return }
                    if note.name == AVPlayerItem.didPlayToEndTimeNotification {
                        self.next(automatic: true)
                    } else { self.failed(song) }
                }
            })
        }
        status = item.observe(\.status, options: [.new]) { [weak self] observed, _ in
            guard observed.status == .failed else { return }
            Task { @MainActor [weak observed] in
                guard let self, let observed, self.player.currentItem === observed else { return }
                self.failed(song)
            }
        }
        player.replaceCurrentItem(with: item)
        progressObserver = player.addPeriodicTimeObserver(
            forInterval: CMTime(seconds: episodes.sleepTimer == nil ? 5 : 1, preferredTimescale: 1), queue: .main
        ) { [weak self] _ in
            MainActor.assumeIsolated {
                if let self, self.playing, !self.sleepExpired() { self.saveProgress() }
            }
        }
        coverTask = Task {
            let image = await source.cover(song.id, pixels: 1024)
            guard !Task.isCancelled else { return }
            artwork = image
            changed?()
        }
        if let seconds {
            if seconds > 0 { seek(seconds) }
        } else {
            library.saveMusicPosition(0, songID: song.id)
            resume()
        }
    }

    private func failed(_ song: Song) {
        pause()
        problem = "Couldn’t play “\(song.title)”. Check its download in Music or skip to the next song."
    }

    func resume() {
        guard current != nil else { return }
        // A manual Play after the sleep deadline starts a new listening session.
        if episodes.sleepRemaining == 0 { episodes.cancelSleepTimer() }
        if player.currentItem?.status == .failed { load(); return }
        do {
            try AudioSession.activate(music: true)
            beforePlay?()
            resumeAfterCall = false
            problem = nil
            player.play()
            playing = true
            changed?()
        } catch {
            problem = error.localizedDescription
            stop()
        }
    }

    func pause() {
        resumeAfterCall = false
        player.pause()
        saveProgress()
        playing = false
        changed?()
    }

    func seek(_ seconds: Double) {
        guard let item = player.currentItem else { return }
        pendingSeek = max(0, seconds)
        saveProgress()
        player.seek(to: CMTime(seconds: max(0, seconds), preferredTimescale: 600)) { [weak self, weak item] finished in
            guard finished else { return }
            Task { @MainActor in
                guard let self, let item, self.player.currentItem === item else { return }
                self.pendingSeek = nil
                self.changed?()
            }
        }
    }

    func interrupted() {
        guard playing, !sleepExpired() else { return }
        pause()
        resumeAfterCall = true
    }

    func ended(shouldResume: Bool) {
        // An interruption ending is not an explicit Play.
        if resumeAfterCall && shouldResume && !sleepExpired() { resume() }
        resumeAfterCall = false
    }
}
