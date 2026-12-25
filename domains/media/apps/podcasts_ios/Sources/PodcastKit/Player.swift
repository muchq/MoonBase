import Foundation
import Observation

/// The platform player. Positions are seconds from the start of the media.
public protocol AudioEngine: AnyObject {
    /// Leaves the engine paused; `play` follows if it should sound.
    func load(_ url: URL, at position: TimeInterval)
    func play(rate: Float)
    func pause()
    func seek(to position: TimeInterval)
    var currentTime: TimeInterval { get }
    /// Nil until the media reports one.
    var duration: TimeInterval? { get }
}

public enum PlaybackRules {
    public static let speeds: [Float] = [0.8, 1.0, 1.2, 1.5, 1.8, 2.0, 2.5, 3.0]

    /// Within 30 seconds of the end, or 5% for short episodes: outros and ads
    /// should not leave an episode unplayed.
    public static func isFinished(position: TimeInterval, duration: TimeInterval?) -> Bool {
        guard let duration, duration > 0 else { return false }
        return duration - position <= min(30, duration * 0.05)
    }

    public static func nextSpeed(after speed: Float) -> Float {
        speeds.first { $0 > speed } ?? speeds[0]
    }
}

/// When playback stops by itself.
public enum SleepTimer: Equatable {
    case at(Date)
    case endOfEpisode

    public static let minutes = [5, 15, 30]
}

/// What is playing, and the listening state it writes back to the library.
@Observable
public final class Player {
    public private(set) var current: Episode?
    public private(set) var isPlaying = false
    /// The rate playing now: the current show's own speed, or the default.
    public private(set) var speed: Float = 1.0
    /// For shows without their own speed; remembered across launches.
    public private(set) var defaultSpeed: Float = 1.0
    public private(set) var pending: [PlayableItem] = []
    public var hasQueuedSongs: Bool {
        pending.contains {
            if case .song = $0 { return true }
            return false
        }
    }

    /// Episode-only projection for download protection and episode menus.
    public var upNext: [Int64] { pending.compactMap(\.episodeID) }
    public private(set) var sleepTimer: SleepTimer?

    /// Where an episode's audio is loaded from: its download, or the stream.
    @ObservationIgnored public var source: (Episode) -> URL = { $0.audioURL }
    @ObservationIgnored private var loadedURL: URL?
    /// Each episode loaded to play, now or next, e.g. to keep it offline.
    @ObservationIgnored public var played: (Episode) -> Void = { _ in }
    @ObservationIgnored private var resumeAfterInterruption = false
    @ObservationIgnored private let library: Library
    @ObservationIgnored private let engine: AudioEngine
    @ObservationIgnored private let now: () -> Date

    public init(library: Library, engine: AudioEngine, now: @escaping () -> Date = Date.init) {
        self.library = library
        self.engine = engine
        self.now = now
        defaultSpeed = Self.savedSpeed(library)
        speed = defaultSpeed
        pending = (try? library.upNext()) ?? []
    }

    private static func savedSpeed(_ library: Library) -> Float {
        (try? library.setting(.speed)).flatMap(Float.init).flatMap(listed) ?? 1.0
    }

    public var position: TimeInterval { engine.currentTime }
    public var duration: TimeInterval? { engine.duration ?? current?.duration }

    /// Resumes from the stored position. A played episode starts over and
    /// becomes unplayed, so its progress is tracked again.
    public func play(_ episode: Episode) throws {
        if let current, current.id == episode.id, !current.isPlayed {
            resume()
            return
        }
        try cue(episode)
        resume()
    }

    /// Loads an episode paused, taking it off the queue, and hands it to
    /// `played`: paused till morning, it is still the one to keep offline.
    /// What can fail comes first, so a failure leaves the queue as it was.
    private func cue(_ episode: Episode) throws {
        savePosition()
        var fresh = try library.episode(id: episode.id) ?? episode
        if fresh.isPlayed {
            try library.setPlayed(at: nil, episodeID: fresh.id)
            fresh.playedAt = nil
            fresh.position = 0
        }
        try library.setSetting(.nowPlaying, to: String(fresh.id))
        removeFromUpNext(episode.id)
        current = fresh
        speed = showSpeed(fresh) ?? defaultSpeed
        load(fresh, at: fresh.position)
        played(fresh)
    }

    /// From a transcript or search hit: `play`, then there.
    public func play(_ episode: Episode, from position: TimeInterval) throws {
        try play(episode)
        seek(to: position)
    }

    /// Nothing, if its episode has gone.
    public func play(_ hit: TranscriptHit) throws {
        guard let episode = try library.episode(id: hit.episodeID) else { return }
        try play(episode, from: hit.start)
    }

    /// The line being played, if the transcript is the current episode's.
    public func cueIndex(in transcript: Transcript) -> Int? {
        current?.id == transcript.episodeID ? transcript.cueIndex(at: position) : nil
    }

    /// Marks any episode played or unplayed, keeping the current one in step
    /// so `tick` neither overwrites nor ignores the change.
    public func setPlayed(_ played: Bool, episodeID: Int64) throws {
        let date = played ? now() : nil
        try library.setPlayed(at: date, episodeID: episodeID)
        guard var episode = current, episode.id == episodeID else { return }
        episode.playedAt = date
        if played { episode.position = 0 }
        current = episode
    }

    /// Switches the current episode to where `source` now says, keeping its
    /// position and play state: to its download once it lands, or to the
    /// stream when it's deleted. Unchanged, nothing reloads.
    public func reloadSource() {
        guard var episode = current, let stored = try? library.episode(id: episode.id) else { return }
        if episode.download != stored.download {
            episode.download = stored.download
            current = episode
        }
        guard source(episode) != loadedURL else { return }
        load(episode, at: engine.currentTime)
        if isPlaying { engine.play(rate: speed) }
    }

    private func load(_ episode: Episode, at position: TimeInterval) {
        let url = source(episode)
        loadedURL = url
        engine.load(url, at: position)
    }

    /// `Library.importOPML`, then catches up with what a backup changed.
    /// What's loaded stays, and moves to its restored place if it hadn't started.
    @discardableResult
    public func importOPML(_ data: Data, replacingSettings: Bool) throws -> Bool {
        savePosition()
        let needsPhoto = try library.importOPML(data, replacingSettings: replacingSettings)
        try reload()
        return needsPhoto
    }

    private func reload() throws {
        defaultSpeed = Self.savedSpeed(library)
        pending = try library.upNext()
        guard let current else {
            speed = defaultSpeed
            return try restore()
        }
        if !current.isPlayed, engine.currentTime == 0, let stored = try library.episode(id: current.id) {
            self.current = stored
            engine.seek(to: stored.position)
        }
        apply(showSpeed(current) ?? defaultSpeed)
    }

    /// The episode playing when the app last quit, loaded paused where it was.
    /// One that has since finished or gone is forgotten.
    public func restore() throws {
        guard let id = try library.setting(.nowPlaying).flatMap(Int64.init) else { return }
        guard let episode = try library.episode(id: id), !episode.isPlayed else {
            return try library.setSetting(.nowPlaying, to: nil)
        }
        current = episode
        speed = showSpeed(episode) ?? defaultSpeed
        load(episode, at: episode.position)
    }


    /// Plays after the current episode, ahead of the rest of the queue.
    public func playNext(_ episode: Episode) {
        guard episode.id != current?.id else { return }
        setUpNext([.episode(episode.id)] + pending.filter { $0.episodeID != episode.id })
    }

    public func playLast(_ episode: Episode) {
        guard episode.id != current?.id else { return }
        setUpNext(pending.filter { $0.episodeID != episode.id } + [.episode(episode.id)])
    }

    /// Before its podcast is removed: episode ids are reused, so its queued
    /// ids would come back as another podcast's episodes.
    public func forgetPodcast(_ podcastID: Int64) throws {
        if current?.podcastID == podcastID { unload() }
        let ids = Set(try library.episodes(podcastID: podcastID).map(\.id))
        setUpNext(pending.filter { !($0.episodeID.map(ids.contains) ?? false) })
    }

    public func removeFromUpNext(_ id: Int64) {
        setUpNext(pending.filter { $0.episodeID != id })
    }

    /// A playback copy keeps queue edits separate from the saved playlist.
    public func loadPlaylist(_ playlist: MixedPlaylist) {
        setUpNext(playlist.items.map { item in
            if let id = item.episodeID { return .replayEpisode(id) }
            return item
        })
    }

    public func enqueueSound(_ preset: TimedMix, next: Bool) {
        setUpNext(next ? [.sound(preset)] + pending : pending + [.sound(preset)])
    }

    public func enqueueSongs(_ ids: [UInt64], next: Bool) {
        let songs = ids.map(PlayableItem.song)
        setUpNext(next ? songs + pending : pending + songs)
    }

    public func clearUpNext() {
        setUpNext([])
    }

    public func removeQueued(at offsets: IndexSet) {
        var rest = pending
        for index in offsets.reversed() where rest.indices.contains(index) { rest.remove(at: index) }
        setUpNext(rest)
    }

    /// As SwiftUI's `onMove` reports it.
    public func moveUpNext(from source: IndexSet, to destination: Int) {
        guard (0...pending.count).contains(destination), source.allSatisfy(pending.indices.contains) else { return }
        let moving = source.map { pending[$0] }
        var rest = pending
        for index in source.reversed() { rest.remove(at: index) }
        let at = destination - source.count { $0 < destination }
        rest.insert(contentsOf: moving, at: at)
        setUpNext(rest)
    }

    /// The queue's episodes that still exist; those that don't are dropped,
    /// so these are the rows `moveUpNext` counts.
    public func upNextEpisodes() throws -> [Episode] {
        let episodes = try upNext.compactMap { try library.episode(id: $0) }
        if episodes.count != upNext.count {
            let valid = Set(episodes.map(\.id))
            setUpNext(pending.filter { $0.episodeID.map(valid.contains) ?? true })
        }
        return episodes
    }

    private func setUpNext(_ items: [PlayableItem]) {
        guard pending != items else { return }
        pending = items
        try? library.setUpNext(items)
    }

    public func setSleepTimer(minutes: Int) {
        sleepTimer = .at(now().addingTimeInterval(TimeInterval(minutes * 60)))
    }

    public func sleepAtEndOfEpisode() {
        sleepTimer = .endOfEpisode
    }

    public func cancelSleepTimer() {
        sleepTimer = nil
    }

    /// Seconds left on a timed sleep; nil for none or the episode's end.
    public var sleepRemaining: TimeInterval? {
        guard case .at(let deadline) = sleepTimer else { return nil }
        return max(0, deadline.timeIntervalSince(now()))
    }

    /// Saves progress and forgets the episode, e.g. when its podcast is removed.
    public func unload() {
        pause()
        sleepTimer = nil
        current = nil
        try? library.setSetting(.nowPlaying, to: nil)
    }

    /// iOS stopped the audio for a call, Siri or an alarm.
    public func interruptionBegan() {
        guard isPlaying else { return }
        pause()
        resumeAfterInterruption = true
    }

    /// iOS says whether to carry on. What was paused by hand, or whose sleep
    /// timer ran out meanwhile, stays paused.
    public func interruptionEnded(shouldResume: Bool) {
        if sleepRemaining == 0 { sleepTimer = nil }
        else if shouldResume, resumeAfterInterruption { resume() }
        resumeAfterInterruption = false
    }

    public func pause() {
        resumeAfterInterruption = false
        if sleepRemaining == 0 { sleepTimer = nil }
        engine.pause()
        isPlaying = false
        savePosition()
    }

    public func togglePlayPause() {
        guard current != nil else { return }
        if isPlaying { pause() } else { resume() }
    }

    public func skip(by seconds: TimeInterval) {
        guard current != nil else { return }
        var target = max(0, engine.currentTime + seconds)
        if let duration { target = min(target, duration) }
        engine.seek(to: target)
    }

    public func seek(to position: TimeInterval) {
        skip(by: position - engine.currentTime)
    }

    /// The player's own control: changes whichever speed is playing, the
    /// current show's or the default.
    public func setSpeed(_ speed: Float) {
        if let current, showSpeed(current) != nil {
            try? library.setSpeed(speed, podcastID: current.podcastID)
        } else {
            setDefault(speed)
        }
        apply(speed)
    }

    /// Settings: leaves a show with its own speed as it is.
    public func setDefaultSpeed(_ speed: Float) {
        setDefault(speed)
        if current.map(showSpeed) ?? nil == nil { apply(speed) }
    }

    /// A show's own speed; nil follows the default.
    public func setSpeed(_ speed: Float?, podcastID: Int64) throws {
        try library.setSpeed(speed, podcastID: podcastID)
        guard let current, current.podcastID == podcastID else { return }
        apply(showSpeed(current) ?? defaultSpeed)
    }

    private func setDefault(_ speed: Float) {
        defaultSpeed = speed
        try? library.setSetting(.speed, to: String(speed))
    }

    private func apply(_ speed: Float) {
        self.speed = speed
        if isPlaying { engine.play(rate: speed) }
    }

    private func showSpeed(_ episode: Episode) -> Float? {
        ((try? library.podcast(id: episode.podcastID)) ?? nil)?.speed.flatMap(Self.listed)
    }

    private static func listed(_ speed: Float) -> Float? {
        PlaybackRules.speeds.contains(speed) ? speed : nil
    }

    /// Call periodically while playing: persists progress and marks the
    /// episode played once it is finished.
    public func tick() {
        if sleepRemaining == 0 {
            sleepTimer = nil
            return pause()
        }
        guard var episode = current, !episode.isPlayed else { return }
        if PlaybackRules.isFinished(position: engine.currentTime, duration: duration) {
            let date = now()
            try? library.setPlayed(at: date, episodeID: episode.id)
            episode.playedAt = date
            current = episode
        } else {
            savePosition()
        }
    }

    /// A song is handed back to the music engine; a mix is started via
    /// `playSound`. A sleeping player leaves either queued, just as it cues
    /// the next episode without starting it.
    @discardableResult
    public func didFinish(music: (any SongLookup)? = nil, playSound: ((TimedMix) -> Void)? = nil) -> Song? {
        let shouldPlay = isPlaying && sleepTimer != .endOfEpisode && sleepRemaining != 0
        isPlaying = false
        resumeAfterInterruption = false
        guard var episode = current else { return nil }
        let date = now()
        try? library.setPlayed(at: date, episodeID: episode.id)
        episode.playedAt = date
        current = episode
        if sleepTimer == .endOfEpisode || sleepRemaining == 0 { sleepTimer = nil }
        if let next = nextQueued(music: music), let id = next.episodeID,
           let episode = try? library.episode(id: id), (try? cue(episode)) != nil {
            if shouldPlay { resume() }
            return nil
        }
        let timer = sleepTimer
        unload()
        if shouldPlay, case let .sound(item) = pending.first, let playSound {
            sleepTimer = timer
            // Start the mix before removing it from Up Next — same order as
            // cueing an episode — so a failed write cannot drop the item.
            playSound(item)
            removeQueued(at: [0])
            return nil
        }
        guard shouldPlay, case let .song(id) = pending.first, let song = music?.song(id: id) else { return nil }
        sleepTimer = timer
        removeQueued(at: [0])
        return song
    }

    /// A nil catalog means loading or no permission. Only prune songs after a scan.
    public func nextQueued(music: (any SongLookup)?) -> PlayableItem? {
        let skipped = pending.prefix { item in
            switch item {
            case let .replayEpisode(id):
                return (try? library.episode(id: id)) == nil
            case let .episode(id):
                guard let episode = try? library.episode(id: id) else { return true }
                return episode.isPlayed
            case let .song(id):
                guard let music else { return false }
                return music.song(id: id) == nil
            case .sound: return false
            }
        }
        if !skipped.isEmpty { setUpNext(Array(pending.dropFirst(skipped.count))) }
        if case .song = pending.first, music == nil { return nil }
        return pending.first
    }

    private func resume() {
        resumeAfterInterruption = false
        if sleepRemaining == 0 { sleepTimer = nil }
        engine.play(rate: speed)
        isPlaying = true
    }

    /// Best effort: a failed write costs a few seconds of progress, not playback.
    private func savePosition() {
        guard let episode = current, !episode.isPlayed else { return }
        try? library.savePosition(engine.currentTime, episodeID: episode.id)
    }
}
