import AVFoundation
import PodcastKit

/// The sound machine: a generated source per color of noise, each at its level
/// in the mix. It plays under an episode instead of stopping it.
@MainActor @Observable
final class SoundMachine {
    private var playback = SoundPlayback()
    var isPlaying: Bool { playback.isPlaying }
    var mix: SoundMix { didSet { applyLevels() } }

    @ObservationIgnored private let engine = AVAudioEngine()
    @ObservationIgnored private var nodes: [NoiseColor: AVAudioSourceNode] = [:]
    @ObservationIgnored private var configurationObserver: NSObjectProtocol?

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
        do {
            try AudioSession.activate()
            try engine.start()
        } catch {
            playback.stop()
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
