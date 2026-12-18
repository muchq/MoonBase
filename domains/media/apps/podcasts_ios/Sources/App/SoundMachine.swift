import AVFoundation
import PodcastKit

/// The sound machine: a generated source per color of noise, each at its level
/// in the mix. It plays under an episode instead of stopping it.
@MainActor @Observable
final class SoundMachine {
    private(set) var failure: String?
    private var playback = SoundPlayback()
    var isPlaying: Bool { playback.isPlaying }
    var timer: SoundTimer? { playback.timer }
    var mix: SoundMix { didSet { applyLevels() } }

    @ObservationIgnored private let engine = AVAudioEngine()
    @ObservationIgnored private var nodes: [NoiseColor: AVAudioSourceNode] = [:]
    @ObservationIgnored private var configurationObserver: NSObjectProtocol?
    /// Runs while there's a timer, fading and then stopping the sound.
    @ObservationIgnored private var ticking: Task<Void, Never>?

    init(mix: SoundMix) {
        self.mix = mix
        let format = AVAudioFormat(standardFormatWithSampleRate: 44_100, channels: 1)!
        for color in NoiseColor.allCases {
            let node = Self.node(NoiseSource(color: color), format: format)
            engine.attach(node)
            engine.connect(node, to: engine.mainMixerNode, format: format)
            nodes[color] = node
        }
        applyLevels()
        // A route change, such as headphones coming out, stops the engine.
        configurationObserver = NotificationCenter.default.addObserver(
            forName: .AVAudioEngineConfigurationChange, object: engine, queue: .main
        ) { [weak self] _ in
            MainActor.assumeIsolated {
                guard let self, self.isPlaying else { return }
                self.run()
            }
        }
    }

    func play() {
        playback.play()
        run()
    }

    func stop() {
        playback.stop()
        engine.pause()
        step()
    }

    func setTimer(minutes: Int?) {
        playback.setTimer(minutes: minutes, now: .now)
        step()
        guard timer != nil, ticking == nil else { return }
        ticking = Task { [weak self] in
            while (try? await Task.sleep(for: .milliseconds(250))) != nil { self?.step() }
        }
    }

    /// Brings the volume to the timer's fade, and stops at its end.
    private func step() {
        let gain = playback.gain(at: .now)
        if !isPlaying { engine.pause() }
        guard timer == nil else {
            engine.mainMixerNode.outputVolume = gain
            return
        }
        engine.mainMixerNode.outputVolume = 1
        ticking?.cancel()
        ticking = nil
    }

    func interruptionBegan() {
        guard isPlaying else { return }
        playback.interruptionBegan()
        engine.pause()
    }

    func interruptionEnded(shouldResume: Bool) {
        playback.interruptionEnded(shouldResume: shouldResume)
        if isPlaying { run() }
    }

    private func run() {
        // A call can outlast the timer while iOS suspends the app.
        step()
        guard isPlaying else { return }
        failure = nil
        do {
            try AudioSession.activate()
            try engine.start()
        } catch {
            stop()
            failure = "Couldn’t start audio. Check your audio output and press Play to try again."
        }
    }

    private func applyLevels() {
        for (color, node) in nodes { node.volume = mix.level(color) }
    }

    /// Built outside the main actor: the block runs on the audio thread.
    private nonisolated static func node(_ source: NoiseSource, format: AVAudioFormat) -> AVAudioSourceNode {
        AVAudioSourceNode(format: format) { _, _, frames, buffers in
            source.render(frames, into: buffers)
        }
    }
}

/// Fills buffers on the audio thread, which alone touches it.
private final class NoiseSource: @unchecked Sendable {
    private var generator: NoiseGenerator

    init(color: NoiseColor) {
        generator = NoiseGenerator(color: color, seed: UInt64.random(in: .min ... .max))
    }

    func render(_ frames: AVAudioFrameCount, into list: UnsafeMutablePointer<AudioBufferList>) -> OSStatus {
        for buffer in UnsafeMutableAudioBufferListPointer(list) {
            guard let samples = buffer.mData?.assumingMemoryBound(to: Float.self) else { continue }
            for index in 0..<Int(frames) { samples[index] = generator.next() }
        }
        return noErr
    }
}
