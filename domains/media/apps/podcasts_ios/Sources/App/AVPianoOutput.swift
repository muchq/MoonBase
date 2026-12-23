import AVFoundation
import os
import PodcastKit

/// Plays Steps' bars as an instrument. The engine starts on the first pluck and stops when Steps
/// isn't showing, so it costs nothing until played.
@MainActor
final class AVPianoOutput {
    private let engine = AVAudioEngine()
    private let synth: OSAllocatedUnfairLock<PluckSynth>
    private let sampleRate: Double
    private var timbre: PluckSynth.Timbre = .balafon

    init() {
        let format = AVAudioFormat(standardFormatWithSampleRate: 44_100, channels: 1)!
        sampleRate = format.sampleRate
        synth = OSAllocatedUnfairLock(initialState: PluckSynth(sampleRate: format.sampleRate, timbre: .balafon))
        let node = Self.node(synth, format: format)
        engine.attach(node)
        engine.connect(node, to: engine.mainMixerNode, format: format)
    }

    /// A new timbre starts over, cutting notes still ringing.
    func pluck(_ frequency: Double, _ timbre: PluckSynth.Timbre) {
        if !engine.isRunning {
            try? AudioSession.activate()
            try? engine.start()
        }
        let restart = timbre != self.timbre
        self.timbre = timbre
        let note = PluckSynth.Note(frequency, timbre: timbre, sampleRate: sampleRate)
        synth.withLock { synth in
            if restart { synth = PluckSynth(sampleRate: synth.sampleRate, timbre: timbre) }
            synth.pluck(note)
        }
    }

    var isRunning: Bool { engine.isRunning }

    /// Cuts what rings too: the synth only moves while the engine pulls on it.
    func stop() {
        engine.stop()
        synth.withLock { $0.silence() }
    }

    /// Built outside the main actor: the block runs on the audio thread.
    private nonisolated static func node(_ synth: OSAllocatedUnfairLock<PluckSynth>, format: AVAudioFormat) -> AVAudioSourceNode {
        AVAudioSourceNode(format: format) { _, _, frames, list in
            synth.withLock { synth in
                for buffer in UnsafeMutableAudioBufferListPointer(list) {
                    guard let samples = buffer.mData?.assumingMemoryBound(to: Float.self) else { continue }
                    for index in 0..<Int(frames) { samples[index] = synth.next() }
                }
            }
            return noErr
        }
    }
}
