import Foundation

/// A rotating speaker cabinet at its fast speed: a horn above 800 Hz and a
/// drum below, each turning at its own rate. Coming round, a rotor is louder
/// and its pitch rises; going away, it's quieter and its pitch falls. Two
/// microphones hear it from different sides, which is the stereo.
/// Allocation-free once built: `next` runs on the audio thread.
struct Leslie: Sendable {
    private struct Rotor: Sendable {
        /// Cycles a sample.
        let step: Double
        /// How far the sound's path swings, in samples each way.
        let swing: Double
        /// How much quieter facing away, as a share of facing you.
        let shade: Double
        var turn = 0.0
        /// The last few samples, a power of two, to read back a moving delay.
        var past = [Float](repeating: 0, count: 64)

        /// The rotor's sound at each microphone.
        mutating func next(_ sample: Float, at place: Int) -> SIMD2<Float> {
            past[place & 63] = sample
            let heard = SIMD2(hear(from: 0, at: place), hear(from: Leslie.apart, at: place))
            turn += step
            if turn >= 1 { turn -= 1 }
            return heard
        }

        private func hear(from side: Double, at place: Int) -> Float {
            let facing = cos(2 * .pi * (turn - side))
            // Nearest when facing, so its delay is shortest.
            let delay = 1 + swing * (1 - facing)
            let whole = Int(delay), part = Float(delay - Double(whole))
            let near = past[(place - whole) & 63], far = past[(place - whole - 1) & 63]
            return (near + (far - near) * part) * Float(1 - shade * (1 - facing) / 2)
        }
    }

    /// Between the microphones, in turns: wide, but short of opposite, which
    /// loses more of the wobble when a mono speaker adds the two.
    private static let apart = 1.0 / 3

    private var horn: Rotor, drum: Rotor
    private var place = 0
    /// The crossover: two one-poles in a row, so the horn gets the rest.
    private let split: Float
    private var low: (Float, Float) = (0, 0)

    init(sampleRate: Double) {
        horn = Rotor(step: 6.7 / sampleRate, swing: 0.000_25 * sampleRate, shade: 0.6)
        drum = Rotor(step: 5.9 / sampleRate, swing: 0.000_1 * sampleRate, shade: 0.45)
        split = Float(1 - exp(-2 * .pi * 800 / sampleRate))
    }

    mutating func next(_ sample: Float) -> SIMD2<Float> {
        low.0 += split * (sample - low.0)
        low.1 += split * (low.0 - low.1)
        let heard = drum.next(low.1, at: place) + horn.next(sample - low.1, at: place)
        place = (place + 1) & 63
        return heard
    }

    /// Empties the cabinet; the rotors stay where they are.
    mutating func silence() {
        low = (0, 0)
        for index in horn.past.indices { horn.past[index] = 0; drum.past[index] = 0 }
    }
}
