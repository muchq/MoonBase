import Foundation
import Observation

/// The platform player. Positions are seconds from the start of the media.
public protocol AudioEngine: AnyObject {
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

/// What is playing, and the listening state it writes back to the library.
@Observable
public final class Player {
    public private(set) var current: Episode?
    public private(set) var isPlaying = false
    public private(set) var speed: Float = 1.0

    @ObservationIgnored private let library: Library
    @ObservationIgnored private let engine: AudioEngine
    @ObservationIgnored private let now: () -> Date

    public init(library: Library, engine: AudioEngine, now: @escaping () -> Date = Date.init) {
        self.library = library
        self.engine = engine
        self.now = now
    }

    public var position: TimeInterval { engine.currentTime }
    public var duration: TimeInterval? { engine.duration ?? current?.duration }

    /// Resumes from the stored position; a played episode starts over.
    public func play(_ episode: Episode) throws {
        if let current, current.id == episode.id, !current.isPlayed {
            resume()
            return
        }
        savePosition()
        let fresh = try library.episode(id: episode.id) ?? episode
        current = fresh
        engine.load(fresh.audioURL, at: fresh.isPlayed ? 0 : fresh.position)
        resume()
    }

    public func pause() {
        engine.pause()
        isPlaying = false
        savePosition()
    }

    public func togglePlayPause() {
        if isPlaying { pause() } else if current != nil { resume() }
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

    public func setSpeed(_ speed: Float) {
        self.speed = speed
        if isPlaying { engine.play(rate: speed) }
    }

    /// Call periodically while playing: persists progress and marks the
    /// episode played once it is finished.
    public func tick() {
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

    /// The engine reached the end of the media.
    public func didFinish() {
        isPlaying = false
        guard var episode = current else { return }
        let date = now()
        try? library.setPlayed(at: date, episodeID: episode.id)
        episode.playedAt = date
        episode.position = 0
        current = episode
    }

    private func resume() {
        engine.play(rate: speed)
        isPlaying = true
    }

    /// Best effort: a failed write costs a few seconds of progress, not playback.
    private func savePosition() {
        guard let episode = current, !episode.isPlayed else { return }
        try? library.savePosition(engine.currentTime, episodeID: episode.id)
    }
}
