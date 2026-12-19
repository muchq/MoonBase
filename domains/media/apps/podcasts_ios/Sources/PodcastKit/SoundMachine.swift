import Foundation
import Observation

/// The platform audio graph. Starting it also activates the audio session.
@MainActor
public protocol SoundOutput: AnyObject {
    var configurationChanged: (() -> Void)? { get set }
    func apply(_ mix: SoundMix)
    func setGain(_ gain: Float)
    func start() throws
    func pause()
}

/// Playback, interruptions and the fade timer share one path to start audio.
@MainActor @Observable
public final class SoundMachine {
    public private(set) var failure: String?
    private var playback = SoundPlayback()
    public var isPlaying: Bool { playback.isPlaying }
    public var timer: SoundTimer? { playback.timer }
    public var mix: SoundMix { didSet { output.apply(mix) } }

    private let output: SoundOutput
    private let now: () -> Date
    @ObservationIgnored private var ticking: Task<Void, Never>?

    public init(mix: SoundMix, output: SoundOutput, now: @escaping () -> Date = Date.init) {
        self.mix = mix
        self.output = output
        self.now = now
        output.apply(mix)
        output.configurationChanged = { [weak self] in
            guard let self, self.isPlaying else { return }
            self.run()
        }
    }

    public func play() {
        playback.play()
        run()
    }

    public func stop() {
        playback.stop()
        step()
    }

    public func setTimer(minutes: Int?) {
        playback.setTimer(minutes: minutes, now: now())
        step()
        guard timer != nil, ticking == nil else { return }
        ticking = Task { [weak self] in
            while (try? await Task.sleep(for: .milliseconds(250))) != nil { self?.step() }
        }
    }

    /// Brings the volume to the timer's fade, and stops at its end.
    private func step() {
        let gain = playback.gain(at: now())
        if !isPlaying { output.pause() }
        guard timer == nil else {
            output.setGain(gain)
            return
        }
        output.setGain(1)
        ticking?.cancel()
        ticking = nil
    }

    public func interruptionBegan() {
        guard isPlaying else { return }
        playback.interruptionBegan()
        output.pause()
    }

    public func interruptionEnded(shouldResume: Bool) {
        playback.interruptionEnded(shouldResume: shouldResume)
        if isPlaying { run() }
    }

    private func run() {
        // A call can outlast the timer while iOS suspends the app.
        step()
        guard isPlaying else { return }
        failure = nil
        do {
            try output.start()
        } catch {
            stop()
            failure = "Couldn’t start audio. Check your audio output and press Play to try again."
        }
    }
}
