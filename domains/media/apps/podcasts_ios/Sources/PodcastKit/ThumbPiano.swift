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
/// synthesis: up to sixteen decaying partials, with a click of noise or a soft
/// swell to start. Samples in -1...1, in stereo. Allocation-free once plucked: `next()`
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
        /// A small choir's "ah": four singers a few cents apart, each with
        /// their own vibrato, singing one waveform shaped by the vowel's
        /// formants. Swells in, then makes room.
        case aahs
        /// Two-operator FM, like an electric piano: bright as it's struck,
        /// mellowing as the modulation fades.
        case fm
        /// Seven detuned saws two octaves below the others, through a resonant
        /// low-pass that snaps open and shuts: a bassy pluck that pops.
        case supersaw
        /// Four ranks of pipes, held then let go: steady, with a breath of
        /// noise as each speaks.
        case pipeOrgan
        /// Nine tonewheel drawbars, held then let go, with percussion on the
        /// attack and a little drive, through a Leslie.
        case rockOrgan
        /// Each note one of the others, picked as it's played.
        case random

        public var name: String {
            switch self {
            case .tongueDrum: "Tongue Drum"
            case .eightOhEight: "808"
            case .fm: "FM Synth"
            case .pipeOrgan: "Pipe Organ"
            case .rockOrgan: "Rock Organ"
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
            case .supersaw: [0.25]
            // Each rank's own harmonics: 8′, 4′, 2⅔′ and 2′, tuned a hair
            // apart so they breathe rather than fuse.
            case .pipeOrgan: [1, 2, 3, 4, 5, 2.0005, 4.001, 6.0015, 2.999, 5.998, 4.0015, 8.003]
            // 8′ first, as it's the note, then 16′, 5⅓′ and up to 1′; last,
            // the percussion.
            case .rockOrgan: [1, 0.5, 1.5, 2, 3, 4, 5, 6, 8, 3]
            case .aahs, .fm, .random: [1]
            }
        }

        /// Each partial's level, for a note at `frequency`.
        fileprivate func levels(at frequency: Double) -> [Float] {
            switch self {
            case .balafon: [1, 0.26, 0.23]
            case .kalimba: [1, 0.3, 0.12]
            case .tongueDrum: [1, 0.02, 0.013]
            case .eightOhEight: [1, 0.25, 0.08]
            case .pipeOrgan: [1, 0.45, 0.25, 0.12, 0.06, 0.5, 0.2, 0.08, 0.3, 0.08, 0.25, 0.08]
            case .rockOrgan: [1, 0.45, 0.4, 0.7, 0.45, 0.4, 0.2, 0.2, 0.3, 0.7]
            case .aahs, .fm, .supersaw, .random: [1]
            }
        }

        /// Seconds for each partial to fall to 1/e; an organ's don't, until
        /// it lets go.
        fileprivate var decays: [Double] {
            switch self {
            case .balafon: [0.1, 0.22, 0.1]
            case .kalimba: [0.9, 0.12, 0.04]
            // 15 dB a second, overtones and all, as recorded.
            case .tongueDrum: [0.58, 0.55, 0.5]
            case .eightOhEight: [0.7, 0.35, 0.2]
            case .aahs: [0.7]
            case .supersaw: [0.07]
            case .pipeOrgan: [Double](repeating: .infinity, count: 12)
            case .rockOrgan: [Double](repeating: .infinity, count: 9) + [0.12]
            case .fm, .random: [0.8]
            }
        }

        /// How long an organ holds a note, as a tap has no length of its own,
        /// and how fast every partial then falls to 1/e.
        fileprivate var release: (after: Double, seconds: Double)? {
            switch self {
            case .pipeOrgan: (0.5, 0.15)
            case .rockOrgan: (0.5, 0.025)
            default: nil
            }
        }

        /// How hard the amplifier is pushed, each note on its own so chords
        /// stay clean.
        fileprivate var drive: Float { self == .rockOrgan ? 0.2 : 0 }

        /// The mallet's or thumb's click: how long and how loud.
        fileprivate var strike: (seconds: Double, level: Float) {
            switch self {
            case .kalimba: (0.002, 0.2)
            case .eightOhEight: (0.001, 0.3)
            case .pipeOrgan: (0.05, 0.12)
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
            case .aahs: 0.2
            case .supersaw: 0.003
            case .pipeOrgan: 0.06
            case .rockOrgan: 0.004
            case .fm, .random: 0.002
            }
        }

        /// Whether a new note takes over from the last: these ring long enough
        /// that a slide would blur.
        fileprivate var oneAtATime: Bool { self == .aahs || self == .eightOhEight }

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
            self == .aahs ? (5.5, 0.004) : (0, 0)
        }

        /// Aahs' singers: each one's tuning, as a share of the note, and
        /// vibrato rate. A few cents apart, so together they shimmer.
        fileprivate static let singers = (tunings: SIMD4<Double>(0.9948, 0.9983, 1.0023, 1.0058),
                                          vibratos: SIMD4<Double>(5.1, 5.7, 5.4, 6.0))

        /// Evens out how loud each sounds: see `testEveryInstrumentIsAboutAsLoud`.
        fileprivate var gain: Float {
            switch self {
            case .balafon: 1.2
            case .kalimba: 0.93
            case .tongueDrum: 1.05
            case .eightOhEight: 0.94
            case .aahs: 0.67
            case .supersaw: 7.2
            case .pipeOrgan: 0.61
            case .rockOrgan: 0.6
            case .fm, .random: 1.09
            }
        }
    }

    /// One cycle of an "ah" at `frequency`, peak 1: every harmonic below
    /// half the sample rate, from a voice falling 6 dB an octave, through
    /// formants at 700, 1220 and 2600 Hz. Slow to build:
    /// see `Note`.
    static func vowel(at frequency: Double, sampleRate: Double, size: Int = 2048) -> [Float] {
        let formants: [(hz: Double, width: Double)] = [(700, 130), (1220, 150), (2600, 220)]
        let harmonics = Int(sampleRate / 2 / (frequency * 1.02))
        let amplitudes = (1...max(harmonics, 1)).map { k -> Double in
            let hz = frequency * Double(k)
            let shape = formants.reduce(1.0) { gain, formant in
                let x = hz / formant.hz
                return gain / sqrt(pow(1 - x * x, 2) + pow(hz * formant.width / (formant.hz * formant.hz), 2))
            }
            return shape / Double(k)
        }
        var table = (0..<size).map { i -> Double in
            let t = 2 * Double.pi * Double(i) / Double(size)
            return amplitudes.enumerated().reduce(0) { sum, harmonic in
                let k = Double(harmonic.offset + 1)
                // Schroeder's phases: in step, the harmonics would pile into a spike.
                return sum + harmonic.element * sin(k * t - .pi * k * (k - 1) / 8)
            }
        }
        let top = table.map(abs).max() ?? 1
        if top > 0 { table = table.map { $0 / top } }
        return table.map(Float.init)
    }

    /// The supersaw's seven saws, as shares of its pitch (about ±25 cents),
    /// their mix, the centre loudest, and where in its cycle each starts.
    static let saws = (tunings: SIMD8<Double>(0.9857, 0.9903, 0.9952, 1, 1.0049, 1.0098, 1.0145, 1),
                       mix: SIMD8<Float>(0.6, 0.6, 0.6, 1, 0.6, 0.6, 0.6, 0) / 4.6,
                       starts: SIMD8<Double>(0, 0.37, 0.71, 0.13, 0.52, 0.89, 0.26, 0))

    /// The supersaw's filter: cutoff from `open` down to `shut` times the
    /// note, falling to 1/e in `seconds`, at resonance `q`.
    static let sawFilter = (open: 16.0, shut: 1.5, seconds: 0.025, q: 2.5)

    public static let voices = 8
    public let sampleRate: Double

    public init(sampleRate: Double, timbre: Timbre) {
        self.sampleRate = sampleRate
        self.timbre = timbre
        slots = [Voice](repeating: Voice(), count: Self.voices)
        fading = slots
        recovery = Float(exp(-1 / (0.3 * sampleRate)))
        let lookahead = max(Int(0.003 * sampleRate), 1)
        waiting = [SIMD2<Float>](repeating: .zero, count: lookahead)
        leslie = Leslie(sampleRate: sampleRate)
        gains = [Float](repeating: 1, count: lookahead)
        gainSum = Double(lookahead)
    }

    /// A note ready to pluck. Building one takes milliseconds when it may be
    /// sung, so build it before taking a lock the audio thread waits on.
    public struct Note: Sendable {
        fileprivate let frequency: Double
        fileprivate var vowel: [Float] = []

        public init(_ frequency: Double, timbre: Timbre, sampleRate: Double) {
            self.frequency = frequency
            guard timbre == .aahs || timbre == .random else { return }
            vowel = PluckSynth.vowel(at: frequency, sampleRate: sampleRate)
            // How far the singers reinforce or cancel depends on the note, so
            // sing it once and level by its loudest 50 ms.
            var voice = Voice(self, timbre: .aahs, sampleRate: sampleRate)
            let window = Int(sampleRate / 20)
            let powers = (0..<8).map { _ in
                (0..<window).reduce(Float(0)) { sum, _ in
                    let sample = voice.next(noise: 0)
                    return sum + sample * sample
                } / Float(window)
            }
            let loudest = sqrt(powers.max()!) / Timbre.aahs.gain
            if loudest > 0 { vowel = vowel.map { $0 / loudest } }
        }
    }

    /// Internal, so the app has to build its `Note` first.
    mutating func pluck(_ frequency: Double) {
        pluck(Note(frequency, timbre: timbre, sampleRate: sampleRate))
    }

    /// Takes a one-at-a-time sound's own last voice, or else a quiet voice, or
    /// else the oldest. The note is one built for this synth's timbre and
    /// sample rate.
    public mutating func pluck(_ note: Note) {
        var sound = timbre
        if sound == .random {
            sound = Timbre.instruments[Int(random() % UInt64(Timbre.instruments.count))]
        }
        var pick = 0
        if sound.oneAtATime, let last = slots.firstIndex(where: { $0.active && $0.timbre == sound }) {
            pick = last
        } else {
            for index in slots.indices {
                if !slots[index].active { pick = index; break }
                if slots[index].age > slots[pick].age { pick = index }
            }
        }
        var voice = Voice(note, timbre: sound, sampleRate: sampleRate)
        if slots[pick].active, slots[pick].timbre == .aahs, sound == .aahs {
            voice.slide(from: slots[pick], sampleRate: sampleRate)
        } else if slots[pick].active {
            slots[pick].fade(over: 0.01 * sampleRate)
            fading[nextFading] = slots[pick]
            nextFading = (nextFading + 1) % fading.count
        }
        slots[pick] = voice
    }

    /// The frequencies still ringing.
    public var sounding: [Double] { slots.filter(\.active).map(\.frequency) }

    /// What each ringing note sounds as: Random's picks, for one.
    public var soundingTimbres: [Timbre] { slots.filter(\.active).map(\.timbre) }

    /// Cuts every voice, ringing or not.
    public mutating func silence() {
        slots = [Voice](repeating: Voice(), count: Self.voices)
        fading = slots
        loudest = 0
        for index in waiting.indices { waiting[index] = .zero; gains[index] = 1 }
        leslie.silence()
        gainSum = Double(gains.count)
    }

    /// The next sample, left and right.
    public mutating func next() -> SIMD2<Float> {
        var dry: Float = 0, cabinet: Float = 0
        for index in slots.indices where slots[index].active {
            let noise = white(), sample = slots[index].next(noise: noise)
            if slots[index].timbre == .rockOrgan { cabinet += sample } else { dry += sample }
        }
        for index in fading.indices where fading[index].active {
            let sample = fading[index].next(noise: 0)
            if fading[index].timbre == .rockOrgan { cabinet += sample } else { dry += sample }
        }
        return limit((leslie.next(cabinet) + dry) * 0.35)
    }

    /// Turns the whole mix down when its peaks pass the ceiling, easing back
    /// over 0.3 s. The mix waits 3 ms while the gain eases to meet it: a gain
    /// that jumps on the peak itself flattens it, which clicks.
    /// Both sides turn down together, or the sound would lean.
    private mutating func limit(_ mix: SIMD2<Float>) -> SIMD2<Float> {
        loudest = max(abs(mix.x), abs(mix.y), loudest * recovery)
        let gain = loudest > Self.ceiling ? Self.ceiling / loudest : 1
        gainSum += Double(gain - gains[place])
        gains[place] = gain
        let ready = waiting[place]
        waiting[place] = mix
        place = (place + 1) % waiting.count
        return ready * Float(gainSum / Double(gains.count))
    }

    private struct Voice: Sendable {
        var frequency: Double = 0
        var timbre: Timbre = .balafon
        var active = false
        var age = 0
        private var count = 0
        private var phases = SIMD16<Double>(), steps = SIMD16<Double>()
        private var levels = SIMD16<Float>(), falls = SIMD16<Float>(repeating: 1)
        private var held = 0, letGo = SIMD16<Float>(repeating: 1), drive: Float = 0
        private var swell: Float = 1, swelling: Float = 0
        private var strikeLength = 0, strikeLevel: Float = 0
        private var glide = 0.0, glideFall = 1.0
        private var modPhase = 0.0, index: Float = 0, indexFall: Float = 1
        private var vibPhase = 0.0, vibStep = 0.0, vibDepth = 0.0
        private var gain: Float = 1
        private var fadeLeft: Float = 1, fading: Float = 0
        /// Aahs' vowel and its four singers' places in it, as cycles.
        private var vowel: [Float] = []
        /// The vowel being left, in a slide, and how much of it remains.
        private var lastVowel: [Float] = [], leaving: Float = 0, leavingStep: Float = 0
        private var singers = SIMD4<Double>(), singerSteps = SIMD4<Double>()
        private var singerVibratos = SIMD4<Double>(), singerVibratoSteps = SIMD4<Double>()
        /// The supersaw's saws, as cycles, and its filter.
        private var saw = false
        private var saws = SIMD8<Double>(), sawSteps = SIMD8<Double>()
        private var cutoff = 0.0, cutoffExcess = 0.0, cutoffFall = 1.0, nyquist = 0.0
        private var low: (Float, Float) = (0, 0)

        init() {}

        init(_ note: Note, timbre: Timbre, sampleRate: Double) {
            frequency = note.frequency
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
            if let release = timbre.release {
                held = Int(release.after * sampleRate)
                letGo = SIMD16(repeating: Float(exp(-1 / (release.seconds * sampleRate))))
            }
            drive = timbre.drive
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
            if timbre == .aahs {
                vowel = note.vowel
                singerSteps = Timbre.singers.tunings * (frequency / sampleRate)
                singerVibratoSteps = Timbre.singers.vibratos * (2 * .pi / sampleRate)
                // Together in the cycle, or their fundamentals cancel; apart
                // in the wobble, so detuning spreads them.
                singers = SIMD4(0, 0, 0, 0)
                singerVibratos = SIMD4(0, 1.6, 3.1, 4.7)
                vibDepth = 0
            }
            if timbre == .supersaw {
                saw = true
                let pitch = frequency * ratios[0]
                sawSteps = PluckSynth.saws.tunings * (pitch / sampleRate)
                saws = PluckSynth.saws.starts
                cutoff = frequency * PluckSynth.sawFilter.shut
                cutoffExcess = frequency * (PluckSynth.sawFilter.open - PluckSynth.sawFilter.shut)
                cutoffFall = exp(-1 / (PluckSynth.sawFilter.seconds * sampleRate))
                nyquist = sampleRate / 2
            }
        }

        mutating func fade(over samples: Double) { fading = Float(1 / samples) }

        /// The same singers move on to a new note: from where they were in
        /// the cycle, at the level they'd reached, sliding to the pitch and
        /// its vowel over about 40 ms.
        mutating func slide(from last: Voice, sampleRate: Double) {
            singers = last.singers
            singerVibratos = last.singerVibratos
            swell = last.swell * last.levels[0]
            glide = last.frequency * (1 + last.glide) / frequency - 1
            glideFall = exp(-1 / (0.012 * sampleRate))
            lastVowel = last.leaving > 0
                ? zip(last.vowel, last.lastVowel).map { $0 + ($1 - $0) * last.leaving } : last.vowel
            leaving = 1
            leavingStep = Float(1 / (0.04 * sampleRate))
        }

        mutating func next(noise: Float) -> Float {
            var sample: Float = 0
            if !vowel.isEmpty {
                let size = Double(vowel.count)
                var chorus: Float = 0
                for singer in 0..<4 {
                    let place = singers[singer] * size
                    let at = Int(place), next = (at + 1) % vowel.count, frac = Float(place - Double(at))
                    let sung = vowel[at] + (vowel[next] - vowel[at]) * frac
                    chorus += sung
                    if leaving > 0 {
                        chorus += (lastVowel[at] + (lastVowel[next] - lastVowel[at]) * frac - sung) * leaving
                    }
                    let wobble = (1 + glide) * (1 + timbre.vibrato.depth * sin(singerVibratos[singer]))
                    singers[singer] += singerSteps[singer] * wobble
                    if singers[singer] >= 1 { singers[singer] -= 1 }
                    singerVibratos[singer] += singerVibratoSteps[singer]
                    if singerVibratos[singer] > 2 * .pi { singerVibratos[singer] -= 2 * .pi }
                }
                leaving = max(leaving - leavingStep, 0)
                sample = levels[0] * chorus / 4
            } else if saw {
                var mix: Float = 0
                for lane in 0..<7 {
                    let phase = saws[lane], step = sawSteps[lane]
                    mix += PluckSynth.saws.mix[lane] * Float(2 * phase - 1 - PluckSynth.blep(phase, step))
                    saws[lane] = phase + step >= 1 ? phase + step - 1 : phase + step
                }
                // A state-variable low-pass, trapezoidal: stable however fast
                // the cutoff moves.
                let g = Float(tan(.pi * min(cutoff + cutoffExcess, nyquist * 0.9) / (2 * nyquist)))
                let k = Float(1 / PluckSynth.sawFilter.q)
                let a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2
                let v3 = mix - low.1
                let v1 = a1 * low.0 + a2 * v3, v2 = low.1 + a2 * low.0 + a3 * v3
                low = (2 * v1 - low.0, 2 * v2 - low.1)
                cutoffExcess *= cutoffFall
                sample = levels[0] * v2
            } else if index > 0 {
                sample = levels[0] * Float(sin(phases[0] + Double(index) * sin(modPhase)))
            } else {
                for partial in 0..<count { sample += levels[partial] * Float(sin(phases[partial])) }
                if drive > 0 { sample = tanh(sample * drive) / drive }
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
            if held > 0, age >= held { levels = levels * letGo }
            age += 1
            fadeLeft -= fading
            if levels.max() < 0.000_1 || fadeLeft <= 0 { active = false }
            return gain * sample * max(fadeLeft, 0)
        }
    }

    /// PolyBLEP: rounds a saw's reset over a sample either side, so it
    /// doesn't alias.
    static func blep(_ phase: Double, _ step: Double) -> Double {
        if phase < step { let t = phase / step; return t + t - t * t - 1 }
        if phase > 1 - step { let t = (phase - 1) / step; return t * t + t + t + 1 }
        return 0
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
    /// Voices taken for a newer note, on their way out.
    private var fading: [Voice]
    private var nextFading = 0
    private static let ceiling: Float = 0.9
    private var loudest: Float = 0
    private let recovery: Float
    /// The last 3 ms of mix, and the gain each moment asked for.
    private var waiting: [SIMD2<Float>], gains: [Float]
    private var gainSum: Double
    /// One cabinet for every rock organ note.
    private var leslie: Leslie
    private var place = 0
    private var state: UInt64 = 0x2545_F491_4F6C_DD1D
}
