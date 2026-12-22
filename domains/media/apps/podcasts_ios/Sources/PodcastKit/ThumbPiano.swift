import Foundation

/// The key Steps' thumb piano plays in: seven notes rising from a tonic in
/// the octave from middle C.
public struct PianoTuning: Equatable, Sendable {
    public enum Scale: String, CaseIterable, Sendable {
        case major
        /// Natural minor.
        case minor

        public var name: String { rawValue.capitalized }

        fileprivate var semitones: [Int] {
            switch self {
            case .major: [0, 2, 4, 5, 7, 9, 11]
            case .minor: [0, 2, 3, 5, 7, 8, 10]
            }
        }
    }

    /// Semitones above C, 0...11.
    public let key: Int
    public let scale: Scale

    public init(key: Int, scale: Scale) {
        self.key = (0..<12).contains(key) ? key : 0
        self.scale = scale
    }

    public static let keyNames = ["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"]

    public var name: String { "\(Self.keyNames[key]) \(scale.name)" }

    /// In hertz, lowest first, in equal temperament from A 440.
    public var notes: [Double] {
        scale.semitones.map { 261.625_565 * pow(2, Double(key + $0) / 12) }
    }

    /// One note a bar. Like the keys of a balafon, longer plays lower: the
    /// busiest day is the tonic, and a tie goes lower on the left.
    public func notes(for steps: [Int]) -> [Double] {
        let notes = notes
        let ranked = steps.indices.sorted { steps[$0] != steps[$1] ? steps[$0] > steps[$1] : $0 < $1 }
        var tuned = [Double](repeating: 0, count: steps.count)
        for (rank, bar) in ranked.enumerated() { tuned[bar] = notes[rank % notes.count] }
        return tuned
    }
}

/// A struck bar or plucked tine, by modal synthesis: three decaying
/// partials over a short strike of noise, and for the balafon the buzz of
/// the membrane on its gourd. Samples in -1...1. Allocation-free once made:
/// it runs on the audio thread.
public struct PluckSynth: Sendable {
    public enum Timbre: String, CaseIterable, Sendable {
        /// A wooden bar over a gourd.
        case balafon
        /// A steel tine.
        case kalimba
        /// A steel tongue, struck softly: near a pure tone, swelling then
        /// fading evenly, matched to a recording.
        case tongueDrum

        public var name: String { self == .tongueDrum ? "Tongue Drum" : rawValue.capitalized }

        /// Each partial's frequency over the note's.
        public var ratios: [Double] {
            switch self {
            case .balafon: [1, 3.93, 9.4]
            case .kalimba: [1, 5.9, 13.5]
            case .tongueDrum: [1, 2, 3]
            }
        }

        fileprivate var levels: [Float] {
            switch self {
            case .balafon: [1, 0.45, 0.18]
            case .kalimba: [1, 0.3, 0.12]
            case .tongueDrum: [1, 0.02, 0.013]
            }
        }

        /// Seconds for each partial to fall to 1/e.
        fileprivate var decays: [Double] {
            switch self {
            case .balafon: [0.32, 0.09, 0.035]
            case .kalimba: [0.9, 0.12, 0.04]
            // 15 dB a second, overtones and all, as recorded.
            case .tongueDrum: [0.58, 0.55, 0.5]
            }
        }

        /// The mallet's or thumb's click: how long and how loud.
        fileprivate var strike: (seconds: Double, level: Float) {
            switch self {
            case .balafon: (0.004, 0.5)
            case .kalimba: (0.002, 0.2)
            case .tongueDrum: (0, 0)
            }
        }

        /// Seconds to swell to full: a soft strike rises, a hard one doesn't.
        fileprivate var swell: Double { self == .tongueDrum ? 0.05 : 0 }

        fileprivate var buzz: Float {
            switch self {
            case .balafon: 0.35
            case .kalimba, .tongueDrum: 0
            }
        }
    }

    public static let voices = 8
    public let sampleRate: Double

    /// `buzz` overrides the timbre's membrane, for tests.
    public init(sampleRate: Double, timbre: Timbre, buzz: Float? = nil) {
        self.sampleRate = sampleRate
        self.timbre = timbre
        self.buzz = buzz ?? timbre.buzz
        let fall = timbre.decays.map { Float(exp(-1 / ($0 * sampleRate))) }
        falls = (fall[0], fall[1], fall[2])
        strikeLength = Int(timbre.strike.seconds * sampleRate)
        slots = [Voice](repeating: Voice(), count: Self.voices)
    }

    /// Takes a quiet voice, or else the oldest.
    public mutating func pluck(_ frequency: Double) {
        var pick = 0
        for index in slots.indices {
            if !slots[index].active { pick = index; break }
            if slots[index].age > slots[pick].age { pick = index }
        }
        slots[pick] = Voice(frequency: frequency, timbre: timbre, sampleRate: sampleRate)
    }

    /// The frequencies still ringing.
    public var sounding: [Double] { slots.filter(\.active).map(\.frequency) }

    public mutating func next() -> Float {
        var sum: Float = 0
        for index in slots.indices where slots[index].active {
            let noise = white()
            sum += slots[index].next(falls: falls, noise: noise, strike: (strikeLength, timbre.strike.level), buzz: buzz)
        }
        return tanh(sum * 0.35)
    }

    private struct Voice: Sendable {
        var frequency: Double = 0
        var active = false
        var age = 0
        private var phases: (Double, Double, Double) = (0, 0, 0)
        private var steps: (Double, Double, Double) = (0, 0, 0)
        private var levels: (Float, Float, Float) = (0, 0, 0)
        private var swell: Float = 1, swelling: Float = 0

        init() {}

        init(frequency: Double, timbre: Timbre, sampleRate: Double) {
            self.frequency = frequency
            active = true
            let step = timbre.ratios.map { 2 * .pi * frequency * $0 / sampleRate }
            steps = (step[0], step[1], step[2])
            // A partial above half the sample rate would fold back down as noise.
            let level = zip(timbre.levels, step).map { $1 < .pi ? $0 : 0 }
            levels = (level[0], level[1], level[2])
            if timbre.swell > 0 {
                swell = 0
                swelling = Float(1 / (timbre.swell * sampleRate))
            }
        }

        mutating func next(falls: (Float, Float, Float), noise: Float, strike: (length: Int, level: Float), buzz: Float) -> Float {
            let body = Float(sin(phases.0))
            var sample = swell * (levels.0 * body + levels.1 * Float(sin(phases.1)) + levels.2 * Float(sin(phases.2)))
            swell = min(swell + swelling, 1)
            if age < strike.length { sample += strike.level * noise * (1 - Float(age) / Float(strike.length)) }
            // The membrane slaps at each crest of the bar's swing.
            let crest = max(0, body)
            sample += buzz * levels.0 * crest * crest * noise
            phases.0 = (phases.0 + steps.0).truncatingRemainder(dividingBy: 2 * .pi)
            phases.1 = (phases.1 + steps.1).truncatingRemainder(dividingBy: 2 * .pi)
            phases.2 = (phases.2 + steps.2).truncatingRemainder(dividingBy: 2 * .pi)
            levels = (levels.0 * falls.0, levels.1 * falls.1, levels.2 * falls.2)
            age += 1
            if levels.0 < 0.000_1 { active = false }
            return sample
        }
    }

    /// SplitMix64, as an even value in -1..<1.
    private mutating func white() -> Float {
        state &+= 0x9E37_79B9_7F4A_7C15
        var z = state
        z = (z ^ (z >> 30)) &* 0xBF58_476D_1CE4_E5B9
        z = (z ^ (z >> 27)) &* 0x94D0_49BB_1331_11EB
        z ^= z >> 31
        return Float(z >> 40) / Float(1 << 23) - 1
    }

    private let timbre: Timbre
    private let buzz: Float
    private let falls: (Float, Float, Float)
    private let strikeLength: Int
    private var slots: [Voice]
    private var state: UInt64 = 0x2545_F491_4F6C_DD1D
}
