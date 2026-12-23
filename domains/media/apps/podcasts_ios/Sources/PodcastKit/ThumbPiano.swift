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

/// A struck bar, plucked tine, drum machine, voice or FM tone, by additive
/// synthesis: up to eight decaying partials, with a click of noise or a soft
/// swell to start. Samples in -1...1. Allocation-free once plucked: `next()`
/// runs on the audio thread.
public struct PluckSynth: Sendable {
    public enum Timbre: String, CaseIterable, Sendable {
        /// A wooden key struck hard, matched to a recording: inharmonic and
        /// short.
        case balafon
        /// A steel tine.
        case kalimba
        /// A steel tongue, struck softly: near a pure tone, swelling then
        /// fading evenly, matched to a recording.
        case tongueDrum
        /// The drum machine's tuned kick: a sine that drops into its note,
        /// with a little drive so a phone's speaker can carry it.
        case eightOhEight
        /// A choir's "ah": whole harmonics shaped by the vowel's formants,
        /// swelling in, with vibrato.
        case aahs
        /// Two-operator FM, like an electric piano: bright as it's struck,
        /// mellowing as the modulation fades.
        case fm
        /// Each note one of the others, picked as it's played.
        case random

        public var name: String {
            switch self {
            case .tongueDrum: "Tongue Drum"
            case .eightOhEight: "808"
            case .fm: "FM Synth"
            default: rawValue.capitalized
            }
        }

        /// Everything but Random: what a note can actually sound as.
        public static let instruments = allCases.filter { $0 != .random }

        /// Each partial's frequency over the note's.
        public var ratios: [Double] {
            switch self {
            case .balafon: [1, 1.74, 2.13]
            case .kalimba: [1, 5.9, 13.5]
            case .tongueDrum: [1, 2, 3]
            case .eightOhEight: [1, 2, 3]
            case .aahs: [1, 2, 3, 4, 5, 6, 7, 8]
            case .fm, .random: [1]
            }
        }

        /// Each partial's level, for a note at `frequency`.
        fileprivate func levels(at frequency: Double) -> [Float] {
            switch self {
            case .balafon: [1, 0.26, 0.23]
            case .kalimba: [1, 0.3, 0.12]
            case .tongueDrum: [1, 0.02, 0.013]
            case .eightOhEight: [1, 0.25, 0.08]
            case .aahs:
                // An "ah": formants near 730, 1090 and 2440 Hz over a gentle
                // fall, so the vowel holds from note to note.
                ratios.map { ratio in
                    let hz = frequency * ratio
                    let formant = { (center: Double, width: Double, gain: Double) in
                        gain / (1 + pow((hz - center) / width, 2))
                    }
                    return Float(0.25 / ratio + formant(730, 160, 1) + formant(1090, 200, 0.5) + formant(2440, 300, 0.15))
                }
            case .fm, .random: [1]
            }
        }

        /// Seconds for each partial to fall to 1/e.
        fileprivate var decays: [Double] {
            switch self {
            case .balafon: [0.1, 0.22, 0.1]
            case .kalimba: [0.9, 0.12, 0.04]
            // 15 dB a second, overtones and all, as recorded.
            case .tongueDrum: [0.58, 0.55, 0.5]
            case .eightOhEight: [0.7, 0.35, 0.2]
            case .aahs: [1.2, 1.2, 1.1, 1.1, 1, 1, 0.9, 0.9]
            case .fm, .random: [0.8]
            }
        }

        /// The mallet's or thumb's click: how long and how loud.
        fileprivate var strike: (seconds: Double, level: Float) {
            switch self {
            case .kalimba: (0.002, 0.2)
            case .eightOhEight: (0.001, 0.3)
            default: (0, 0)
            }
        }

        /// Seconds to swell to full: a soft strike rises, a hard one doesn't.
        fileprivate var swell: Double {
            switch self {
            case .balafon: 0.009
            case .kalimba: 0
            case .tongueDrum: 0.05
            case .eightOhEight: 0.001
            case .aahs: 0.12
            case .fm, .random: 0.002
            }
        }

        /// The 808's drop: how far above its note it starts, and how fast it
        /// falls to 1/e of the way.
        fileprivate var glide: (from: Double, seconds: Double) {
            self == .eightOhEight ? (1.5, 0.02) : (1, 1)
        }

        /// FM's modulator, at the note's pitch: its depth in radians, and how
        /// fast that falls to 1/e.
        fileprivate var modulation: (index: Float, seconds: Double) {
            self == .fm ? (2.5, 0.25) : (0, 1)
        }

        /// A singer's wobble: rate in hertz and depth as a share of pitch.
        fileprivate var vibrato: (hz: Double, depth: Double) {
            self == .aahs ? (5.5, 0.006) : (0, 0)
        }

        /// Evens out how loud each sounds: see `testEveryInstrumentIsAboutAsLoud`.
        fileprivate var gain: Float {
            switch self {
            case .balafon: 1.2
            case .kalimba: 0.93
            case .tongueDrum: 1.05
            case .eightOhEight: 0.94
            case .aahs: 0.82
            case .fm, .random: 1.09
            }
        }
    }

    public static let voices = 8
    public let sampleRate: Double

    public init(sampleRate: Double, timbre: Timbre) {
        self.sampleRate = sampleRate
        self.timbre = timbre
        slots = [Voice](repeating: Voice(), count: Self.voices)
    }

    /// Takes a quiet voice, or else the oldest.
    public mutating func pluck(_ frequency: Double) {
        var pick = 0
        for index in slots.indices {
            if !slots[index].active { pick = index; break }
            if slots[index].age > slots[pick].age { pick = index }
        }
        var sound = timbre
        if sound == .random {
            sound = Timbre.instruments[Int(random() % UInt64(Timbre.instruments.count))]
        }
        slots[pick] = Voice(frequency: frequency, timbre: sound, sampleRate: sampleRate)
    }

    /// The frequencies still ringing.
    public var sounding: [Double] { slots.filter(\.active).map(\.frequency) }

    /// What each ringing note sounds as: Random's picks, for one.
    public var soundingTimbres: [Timbre] { slots.filter(\.active).map(\.timbre) }

    /// Cuts every voice, ringing or not.
    public mutating func silence() {
        slots = [Voice](repeating: Voice(), count: Self.voices)
    }

    public mutating func next() -> Float {
        var sum: Float = 0
        for index in slots.indices where slots[index].active {
            let noise = white()
            sum += slots[index].next(noise: noise)
        }
        return tanh(sum * 0.35)
    }

    private struct Voice: Sendable {
        var frequency: Double = 0
        var timbre: Timbre = .balafon
        var active = false
        var age = 0
        private var count = 0
        private var phases = SIMD8<Double>(), steps = SIMD8<Double>()
        private var levels = SIMD8<Float>(), falls = SIMD8<Float>(repeating: 1)
        private var swell: Float = 1, swelling: Float = 0
        private var strikeLength = 0, strikeLevel: Float = 0
        private var glide = 0.0, glideFall = 1.0
        private var modPhase = 0.0, index: Float = 0, indexFall: Float = 1
        private var vibPhase = 0.0, vibStep = 0.0, vibDepth = 0.0
        private var gain: Float = 1

        init() {}

        init(frequency: Double, timbre: Timbre, sampleRate: Double) {
            self.frequency = frequency
            self.timbre = timbre
            active = true
            let ratios = timbre.ratios, level = timbre.levels(at: frequency), decay = timbre.decays
            count = ratios.count
            let top = timbre.glide.from * (1 + timbre.vibrato.depth)
            for partial in 0..<count {
                steps[partial] = 2 * .pi * frequency * ratios[partial] / sampleRate
                // A partial above half the sample rate would fold back down as noise.
                levels[partial] = steps[partial] * top < .pi ? level[partial] : 0
                falls[partial] = Float(exp(-1 / (decay[partial] * sampleRate)))
            }
            if timbre.swell > 0 {
                swell = 0
                swelling = Float(1 / (timbre.swell * sampleRate))
            }
            strikeLength = Int(timbre.strike.seconds * sampleRate)
            strikeLevel = timbre.strike.level
            glide = timbre.glide.from - 1
            glideFall = exp(-1 / (timbre.glide.seconds * sampleRate))
            index = timbre.modulation.index
            indexFall = Float(exp(-1 / (timbre.modulation.seconds * sampleRate)))
            vibStep = 2 * .pi * timbre.vibrato.hz / sampleRate
            vibDepth = timbre.vibrato.depth
            gain = timbre.gain
        }

        mutating func next(noise: Float) -> Float {
            var sample: Float = 0
            if index > 0 {
                sample = levels[0] * Float(sin(phases[0] + Double(index) * sin(modPhase)))
            } else {
                for partial in 0..<count { sample += levels[partial] * Float(sin(phases[partial])) }
            }
            sample *= swell
            swell = min(swell + swelling, 1)
            if age < strikeLength { sample += strikeLevel * noise * (1 - Float(age) / Float(strikeLength)) }
            let bend = (1 + glide) * (1 + vibDepth * sin(vibPhase))
            phases = phases + steps * bend
            for partial in 0..<count where phases[partial] > 2 * .pi { phases[partial] -= 2 * .pi }
            modPhase += steps[0] * bend
            if modPhase > 2 * .pi { modPhase -= 2 * .pi }
            vibPhase += vibStep
            if vibPhase > 2 * .pi { vibPhase -= 2 * .pi }
            glide *= glideFall
            index *= indexFall
            levels = levels * falls
            age += 1
            if levels.max() < 0.000_1 { active = false }
            return gain * sample
        }
    }

    /// SplitMix64.
    private mutating func random() -> UInt64 {
        state &+= 0x9E37_79B9_7F4A_7C15
        var z = state
        z = (z ^ (z >> 30)) &* 0xBF58_476D_1CE4_E5B9
        z = (z ^ (z >> 27)) &* 0x94D0_49BB_1331_11EB
        return z ^ (z >> 31)
    }

    /// An even value in -1..<1.
    private mutating func white() -> Float {
        Float(random() >> 40) / Float(1 << 23) - 1
    }

    private let timbre: Timbre
    private var slots: [Voice]
    private var state: UInt64 = 0x2545_F491_4F6C_DD1D
}
