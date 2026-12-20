import Foundation
import Observation

extension TimedMix {
    public var title: String {
        NoiseColor.allCases.filter { mix.level($0) > 0 }.map(\.name).joined(separator: " + ") + " Noise"
    }
}

/// Unlike the independent Sound tab timer, a queued item measures listening
/// time. Pausing or interrupting it freezes the countdown.
@MainActor @Observable
public final class QueuedSound {
    public private(set) var current: TimedMix?
    private var deadline: Date?
    private var frozen: TimeInterval = 0
    private var interrupted = false
    private let machine: SoundMachine
    private let library: Library
    private let now: () -> Date
    @ObservationIgnored private var task: Task<Void, Never>?
    @ObservationIgnored private var lastSave: Date?
    @ObservationIgnored public var finished: () -> Void = {}
    @ObservationIgnored public var changed: () -> Void = {}
    @ObservationIgnored public var sleepExpired: () -> Bool = { false }

    public var isPlaying: Bool { deadline != nil }
    public var remaining: TimeInterval {
        deadline.map { max(0, min(frozen, $0.timeIntervalSince(now()))) } ?? frozen
    }

    private struct Saved: Codable {
        let item: TimedMix
        let remaining: TimeInterval
    }

    public init(library: Library, output: SoundOutput, now: @escaping () -> Date = Date.init) {
        self.library = library
        self.now = now
        machine = SoundMachine(mix: SoundMix(), output: output, now: now)
        if let value = try? library.setting("queued_sound"),
           let saved = try? JSONDecoder().decode(Saved.self, from: Data(value.utf8)),
           saved.remaining > 0, saved.remaining <= saved.item.duration {
            current = saved.item
            frozen = saved.remaining
        }
    }

    public func save() {
        guard let current, let data = try? JSONEncoder().encode(Saved(item: current, remaining: remaining)) else { return }
        try? library.setSetting("queued_sound", to: String(decoding: data, as: UTF8.self))
    }

    public func play(_ item: TimedMix) {
        stop()
        current = item
        frozen = item.duration
        resume()
    }

    public func resume() {
        guard let current, !isPlaying else { return }
        interrupted = false
        // Manual Play after the sleep deadline starts a new listening session.
        _ = sleepExpired()
        machine.mix = current.mix
        machine.play()
        if machine.isPlaying {
            deadline = now().addingTimeInterval(frozen)
            lastSave = now()
            task = Task { [weak self] in
                while (try? await Task.sleep(for: .milliseconds(250))) != nil {
                    guard let self else { return }
                    self.tick()
                }
            }
        }
        save()
        changed()
    }

    public var failure: String? { machine.failure }

    public func pause() {
        interrupted = false
        guard isPlaying else { return }
        frozen = remaining
        deadline = nil
        task?.cancel()
        machine.stop()
        save()
        changed()
    }

    public func stop() {
        guard current != nil else { return }
        task?.cancel()
        machine.stop()
        interrupted = false
        deadline = nil
        frozen = 0
        current = nil
        try? library.setSetting("queued_sound", to: nil)
        changed()
    }

    public func next() {
        guard current != nil else { return }
        if sleepExpired() { pause(); return }
        stop()
        finished()
    }

    func tick() {
        guard isPlaying else { return }
        if sleepExpired() || !machine.isPlaying { pause() }
        else if remaining == 0 { next() }
        else if now().timeIntervalSince(lastSave ?? .distantPast) >= 5 {
            lastSave = now()
            save()
        }
    }

    public func interruptionBegan() {
        guard isPlaying else { return }
        pause()
        interrupted = true
    }

    public func interruptionEnded(shouldResume: Bool) {
        defer { interrupted = false }
        if interrupted && shouldResume && !sleepExpired() { resume() }
    }
}
