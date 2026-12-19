import AVFoundation
import PodcastKit

/// A generated source per color of noise, mixed under podcast playback.
@MainActor
final class AVSoundOutput: SoundOutput {
    var configurationChanged: (() -> Void)?
    private let engine = AVAudioEngine()
    private var nodes: [NoiseColor: AVAudioSourceNode] = [:]
    private var configurationObserver: NSObjectProtocol?

    init() {
        let format = AVAudioFormat(standardFormatWithSampleRate: 44_100, channels: 1)!
        for color in NoiseColor.allCases {
            let node = Self.node(NoiseSource(color: color), format: format)
            engine.attach(node)
            engine.connect(node, to: engine.mainMixerNode, format: format)
            nodes[color] = node
        }
        // A route change, such as headphones coming out, stops the engine.
        configurationObserver = NotificationCenter.default.addObserver(
            forName: .AVAudioEngineConfigurationChange, object: engine, queue: .main
        ) { [weak self] _ in
            MainActor.assumeIsolated {
                self?.configurationChanged?()
            }
        }
    }

    func start() throws {
        try AudioSession.activate()
        try engine.start()
    }

    func pause() { engine.pause() }

    func setGain(_ gain: Float) { engine.mainMixerNode.outputVolume = gain }

    func apply(_ mix: SoundMix) {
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
