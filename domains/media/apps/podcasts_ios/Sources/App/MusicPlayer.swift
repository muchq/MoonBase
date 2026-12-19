import AVFoundation
import MediaPlayer
import Observation
import PodcastKit
import UIKit

@MainActor @Observable
final class MusicPlayer {
    let source: any MusicSource
    private let demo: Bool
    private(set) var catalog: MusicCatalog?
    private(set) var access = MPMediaLibraryAuthorizationStatus.notDetermined
    private(set) var loading = false
    private(set) var readFailed = false
    private(set) var queue = MusicQueue()
    private(set) var playing = false
    private(set) var artwork: UIImage?
    var problem: String?
    var current: Song? { queue.current.flatMap { catalog?.byID[$0] } }
    var position: Double {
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

    init(demo: Bool) {
        self.demo = demo
        source = demo ? DemoMusic() : DeviceMusic()
    }

    func refresh(ifOpened: Bool = false) {
        if ifOpened && !libraryAccess.opened { return }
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
            if current != nil { stop() }
            catalog = nil
            return
        }
        loading = true
        refreshTask = Task {
            try? await Task.sleep(for: .milliseconds(250))
            guard !Task.isCancelled else { return }
            defer { if !Task.isCancelled { loading = false } }
            do {
                let result = try await source.read()
                guard !Task.isCancelled else { return }
                if let song = current, result.byID[song.id]?.url != song.url { stop() }
                queue.retainAvailable(Set(result.byID.keys))
                catalog = result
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
        load()
    }

    func enqueue(_ song: Song, next: Bool) {
        guard current != nil else { play([song]); return }
        queue.enqueue(song.id, next: next)
    }

    func remove(_ index: Int) { queue.remove(at: index) }
    func select(_ index: Int) { queue.select(index); load() }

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
        if queue.advance(automatic: automatic) { load() }
        else { pause(); seek(0) }
    }

    private func clearItem() {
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
        clearItem()
        queue = MusicQueue()
        changed?()
    }

    private func load() {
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
        coverTask = Task {
            let image = await source.cover(song.id, pixels: 1024)
            guard !Task.isCancelled else { return }
            artwork = image
            changed?()
        }
        resume()
    }

    private func failed(_ song: Song) {
        pause()
        problem = "Couldn’t play “\(song.title)”. Check its download in Music or skip to the next song."
    }

    func resume() {
        guard current != nil else { return }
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
        playing = false
        changed?()
    }

    func seek(_ seconds: Double) {
        player.seek(to: CMTime(seconds: max(0, seconds), preferredTimescale: 600)) { [weak self] _ in
            Task { @MainActor in self?.changed?() }
        }
    }

    func interrupted() {
        guard playing else { return }
        pause()
        resumeAfterCall = true
    }

    func ended(shouldResume: Bool) {
        if resumeAfterCall && shouldResume { resume() }
        resumeAfterCall = false
    }
}
