@testable import PodcastKit
import XCTest

/// Steps' thumb piano: seven bars tuned to a key, the tallest bar the lowest
/// note, and a struck voice, balafon, kalimba or tongue drum, that rings and
/// dies away.
final class ThumbPianoTests: XCTestCase {
    private func hz(_ notes: [Double]) -> [Double] { notes.map { ($0 * 100).rounded() / 100 } }

    func testCMajorRisesFromMiddleC() {
        XCTAssertEqual(hz(PianoTuning(key: 0, scale: .major).notes),
                       [261.63, 293.66, 329.63, 349.23, 392.0, 440.0, 493.88])
    }

    func testAMinorIsTheNaturalMinorFromA() {
        XCTAssertEqual(hz(PianoTuning(key: 9, scale: .minor).notes),
                       [440.0, 493.88, 523.25, 587.33, 659.26, 698.46, 783.99])
    }

    /// Every key's lowest note is in the octave from middle C.
    func testEachKeyStartsInTheOctaveFromMiddleC() {
        for key in 0..<12 {
            let tonic = PianoTuning(key: key, scale: .major).notes[0]
            XCTAssertGreaterThanOrEqual(tonic, 261.6, "key \(key)")
            XCTAssertLessThan(tonic, 523.2, "key \(key)")
        }
    }

    func testKeysAreNamedWithSharps() {
        XCTAssertEqual(PianoTuning.keyNames, ["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"])
        XCTAssertEqual(PianoTuning(key: 6, scale: .minor).name, "F♯ Minor")
    }

    /// Like the keys of a balafon, longer plays lower: the busiest day is the
    /// tonic, the quietest the seventh. A tie goes lower on the left.
    func testTheTallestBarIsTheLowestNote() {
        let notes = PianoTuning(key: 0, scale: .major).notes
        let tuned = PianoTuning(key: 0, scale: .major).notes(for: [300, 900, 100, 900, 0, 500, 700])
        XCTAssertEqual(tuned, [notes[4], notes[0], notes[5], notes[1], notes[6], notes[3], notes[2]])
    }

    /// Fewer than seven bars take the lowest notes.
    func testAShortWeekUsesTheLowestNotes() {
        let notes = PianoTuning(key: 0, scale: .major).notes
        XCTAssertEqual(PianoTuning(key: 0, scale: .major).notes(for: [1, 2]), [notes[1], notes[0]])
    }

    // MARK: the voice

    /// Both channels, as a pair a sample.
    private func stereo(_ synth: inout PluckSynth, seconds: Double) -> [SIMD2<Float>] {
        (0..<Int(seconds * synth.sampleRate)).map { _ in synth.next() }
    }

    /// The left channel: the right is the same for all but the Leslie.
    private func render(_ synth: inout PluckSynth, seconds: Double) -> [Float] {
        stereo(&synth, seconds: seconds).map(\.x)
    }

    private func peak(_ x: some Collection<Float>) -> Float { x.map(abs).max() ?? 0 }

    func testSilentUntilPlucked() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .kalimba)
        XCTAssertEqual(peak(render(&synth, seconds: 0.1)), 0)
    }

    func testAPluckRingsThenDiesAway() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .kalimba)
        synth.pluck(440)
        let first = render(&synth, seconds: 0.1)
        _ = render(&synth, seconds: 4.4)
        let late = render(&synth, seconds: 0.5)
        XCTAssertGreaterThan(peak(first), 0.3)
        XCTAssertLessThan(peak(late), peak(first) / 50)
    }

    /// Counted by zero crossings over the ring, after the bright attack fades.
    func testAPluckSoundsAtItsPitch() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .kalimba)
        synth.pluck(440)
        _ = render(&synth, seconds: 0.3)
        let ring = render(&synth, seconds: 0.5)
        let crossings = zip(ring, ring.dropFirst()).filter { $0 < 0 && $1 >= 0 }.count
        XCTAssertEqual(Double(crossings) / 0.5, 440, accuracy: 6)
    }

    /// A glissando over every bar, twice, never clips.
    func testManyPlucksStayInRange() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .kalimba)
        for frequency in PianoTuning(key: 0, scale: .major).notes + PianoTuning(key: 0, scale: .major).notes {
            synth.pluck(frequency)
            XCTAssertLessThanOrEqual(peak(render(&synth, seconds: 0.01)), 1)
        }
    }

    /// Past its voices, a new pluck takes the oldest one's place.
    func testANewPluckStealsTheOldestVoice() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .kalimba)
        for frequency in 1...PluckSynth.voices {
            synth.pluck(Double(frequency) * 100)
            _ = render(&synth, seconds: 0.01)
        }
        synth.pluck(5000)
        XCTAssertEqual(synth.sounding.sorted(), ((2...PluckSynth.voices).map { Double($0) * 100 } + [5000]).sorted())
    }

    // MARK: timbre

    /// Stopping the piano cuts what rings, so a note played later starts alone.
    func testSilenceCutsEveryVoice() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .kalimba)
        synth.pluck(440)
        synth.pluck(660)
        _ = render(&synth, seconds: 0.05)
        synth.silence()
        XCTAssertEqual(synth.sounding, [])
        XCTAssertEqual(render(&synth, seconds: 0.01).map(abs).max(), 0)
        synth.pluck(330)
        XCTAssertEqual(synth.sounding, [330])
    }

    /// A voice frees up once every partial is quiet, not just the first: the
    /// balafon's 1.74 overtone outlasts its fundamental.
    func testAVoiceRingsUntilItsLastPartialIsQuiet() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .balafon)
        synth.pluck(225)
        _ = render(&synth, seconds: 1.2)
        XCTAssertEqual(synth.sounding, [225], "the overtone still rings")
        _ = render(&synth, seconds: 2)
        XCTAssertEqual(synth.sounding, [])
    }

    /// Energy at `frequency`, by Goertzel, over `x`.
    private func energy(_ x: [Float], at frequency: Double, sampleRate: Double = 44_100) -> Double {
        let w = 2 * Double.pi * frequency / sampleRate, c = 2 * cos(w)
        var s1 = 0.0, s2 = 0.0
        for sample in x { let s0 = Double(sample) + c * s1 - s2; s2 = s1; s1 = s0 }
        return (s1 * s1 + s2 * s2 - c * s1 * s2) / Double(x.count * x.count)
    }

    private func strike(_ timbre: PluckSynth.Timbre, _ frequency: Double = 220, seconds: Double = 0.2) -> [Float] {
        var synth = PluckSynth(sampleRate: 44_100, timbre: timbre)
        synth.pluck(frequency)
        return render(&synth, seconds: seconds)
    }

    /// The recorded balafon's strongest overtone is under twice its pitch; a
    /// tine's is near six times.
    func testEachInstrumentHasItsOwnOvertone() {
        let balafon = strike(.balafon, seconds: 0.08), kalimba = strike(.kalimba, seconds: 0.08)
        XCTAssertGreaterThan(energy(balafon, at: 220 * PluckSynth.Timbre.balafon.ratios[1]),
                             20 * energy(balafon, at: 220 * PluckSynth.Timbre.kalimba.ratios[1]))
        XCTAssertGreaterThan(energy(kalimba, at: 220 * PluckSynth.Timbre.kalimba.ratios[1]),
                             20 * energy(kalimba, at: 220 * PluckSynth.Timbre.balafon.ratios[1]))
        XCTAssertEqual(PluckSynth.Timbre.balafon.ratios[1], 1.74, accuracy: 0.05)
        XCTAssertEqual(PluckSynth.Timbre.kalimba.ratios[1], 5.9, accuracy: 0.5)
    }

    /// A partial above half the sample rate is dropped, not folded back down
    /// as a stray tone: a 4 kHz tine's second partial, 23.6 kHz, would fold
    /// to 20.5 kHz.
    func testAPartialPastNyquistIsDropped() {
        let high = strike(.kalimba, 4000, seconds: 0.05)
        XCTAssertLessThan(energy(high, at: 44_100 - 4000 * PluckSynth.Timbre.kalimba.ratios[1]),
                          energy(high, at: 4000) / 10_000)
    }

    /// Wood stops ringing well before a steel tine.
    func testTheBalafonDiesBeforeTheKalimba() {
        let balafon = strike(.balafon, seconds: 1.2).suffix(4410), kalimba = strike(.kalimba, seconds: 1.2).suffix(4410)
        XCTAssertLessThan(peak(balafon) * 5, peak(kalimba))
    }

    /// Matched to a recorded balafon key: struck hard, at full in about
    /// 9 ms, with inharmonic overtones at 1.74 and 2.13 times its pitch near
    /// 12 dB down, and gone in under half a second.
    func testTheBalafonMatchesItsRecording() {
        // From its first sound: the limiter's look-ahead comes before it.
        let x = Array(strike(.balafon, 225, seconds: 0.51).drop { $0 == 0 })
        let attack = Double(x.prefix(4410).map(abs).enumerated().max { $0.element < $1.element }!.offset) / 44_100
        XCTAssertEqual(attack, 0.009, accuracy: 0.005)
        XCTAssertLessThan(peak(x.prefix(44)), peak(x.prefix(4410)) / 4, "rises over its first milliseconds")
        let early = Array(x[441..<2646])
        let db: (Double) -> Double = { 10 * log10(self.energy(early, at: $0) / self.energy(early, at: 225)) }
        XCTAssertEqual(db(225 * 1.74), -12, accuracy: 4)
        XCTAssertEqual(db(225 * 2.13), -13, accuracy: 4)
        XCTAssertLessThan(peak(x[17_640..<19_845]), peak(x[441..<2646]) / 18, "25 dB down by 0.4 s")
    }

    /// Matched to a recorded steel tongue drum: a soft swell to its peak in
    /// about 50 ms, overtones only at whole multiples and 30 dB down, and an
    /// even fade near 15 dB a second.
    func testTheTongueDrumSwellsThenFadesEvenly() {
        let x = strike(.tongueDrum, 342, seconds: 2.2)
        let attack = Double(x.prefix(8820).map(abs).enumerated().max { $0.element < $1.element }!.offset) / 44_100
        XCTAssertEqual(attack, 0.05, accuracy: 0.02)
        let ring = Array(x[4410..<13_230])
        XCTAssertLessThan(energy(ring, at: 684), energy(ring, at: 342) / 1000, "2× at least 30 dB down")
        XCTAssertLessThan(energy(ring, at: 342 * 5.9), energy(ring, at: 342) / 10_000, "no tine overtone")
        let db: (Int) -> Double = { at in 20 * log10(Double(self.peak(x[at..<(at + 2205)]))) }
        XCTAssertEqual((db(4410) - db(70_560)) / 1.5, 15, accuracy: 3)
    }

    // MARK: more instruments (#1950)

    private func repeats(_ x: [Float], every lag: Int) -> Double {
        zip(x, x.dropFirst(lag)).reduce(0) { $0 + Double($1.0 * $1.1) }
    }

    /// The strongest repeat in the ring, by autocorrelation, as a frequency.
    private func pitch(_ x: [Float], near frequency: Double, sampleRate: Double = 44_100) -> Double {
        let lags = Int(sampleRate / frequency / 1.5)...Int(sampleRate / frequency * 1.5)
        let best = lags.max { repeats(x, every: $0) < repeats(x, every: $1) }!
        return sampleRate / Double(best)
    }

    /// Every harmonic instrument, 808 and FM included, rings at the note it
    /// was given, not a glide away; the supersaw two octaves below, so Random
    /// keeps the key. The balafon's inharmonic wood pulls a repeat off its
    /// note; its pitch is its recording's.
    func testEveryInstrumentSoundsAtItsNote() {
        for timbre in PluckSynth.Timbre.instruments {
            XCTAssertEqual(timbre.ratios[0], timbre == .supersaw ? 0.25 : 1, "\(timbre)")
            guard timbre != .balafon else { continue }
            for note in [261.63, 392.0] {
                var synth = PluckSynth(sampleRate: 44_100, timbre: timbre)
                synth.pluck(note)
                _ = render(&synth, seconds: 0.15)
                let ring = render(&synth, seconds: 0.06)
                let heard = note * timbre.ratios[0]
                XCTAssertEqual(pitch(ring, near: heard), heard, accuracy: heard * 0.01, "\(timbre) at \(note)")
                // A tone an octave up repeats at this lag too, but as well at half of it.
                let lag = Int(44_100 / heard)
                XCTAssertLessThan(repeats(ring, every: lag / 2), 0.9 * repeats(ring, every: lag), "\(timbre) at \(note), not an octave up")
            }
        }
    }

    /// Each note's loudness in C major, as the loudest 50 ms of its first
    /// 400 ms, over both channels.
    private func loudness(_ timbre: PluckSynth.Timbre) -> [Double] {
        PianoTuning(key: 0, scale: .major).notes.map { note -> Double in
            let x = strikeStereo(timbre, note, seconds: 0.4)
            let windows = stride(from: 0, to: x.count - 2205, by: 441).map { start in
                sqrt(x[start..<(start + 2205)].reduce(0) { $0 + Double(($1 * $1).sum()) / 2 } / 2205)
            }
            return 20 * log10(windows.max()!)
        }
    }

    /// Neither switching sounds nor going from bar to bar jumps the volume:
    /// every note of every instrument peaks within 1.5 dB of the rest.
    func testEveryInstrumentIsAboutAsLoud() {
        let levels = Dictionary(uniqueKeysWithValues: PluckSynth.Timbre.instruments.map { ($0, loudness($0)) })
        let all = levels.values.flatMap { $0 }
        let mean = all.reduce(0, +) / Double(all.count)
        for (timbre, notes) in levels {
            for level in notes { XCTAssertEqual(level, mean, accuracy: 1.5, "\(timbre): \(notes)") }
        }
    }

    /// The 808 drops into its note, like the drum machine's tuned kick.
    func testThe808DropsIntoItsNote() {
        let x = strike(.eightOhEight, 220, seconds: 0.2)
        XCTAssertGreaterThan(pitch(Array(x[0..<441]), near: 300), 250, "starts above its note")
        XCTAssertEqual(pitch(Array(x[4410..<8820]), near: 220), 220, accuracy: 2.2)
    }

    /// FM starts bright and mellows: its overtones fade faster than its note.
    func testFMBrightensThenMellows() {
        let x = strike(.fm, 220, seconds: 1)
        let early = Array(x[441..<4410]), late = Array(x[30_870..<34_839])
        let ratio: ([Float]) -> Double = { self.energy($0, at: 660) / self.energy($0, at: 220) }
        XCTAssertGreaterThan(ratio(early), 10 * ratio(late))
    }

    /// Aahs swell in like a voice, rather than striking.
    func testAahsSwellIn() {
        let x = strike(.aahs, 220, seconds: 0.4)
        XCTAssertLessThan(peak(x.prefix(441)), peak(x[4410..<8820]) / 4)
    }

    /// Aahs are heard at their note: in the vowel each singer sings, no
    /// overtone stands more than 6 dB over the fundamental, or the ear hears
    /// the note an octave and a fifth up. Measured on one singer: together
    /// they beat, which is the chorus.
    func testAahsKeepTheirFundamental() {
        for note in [196.0, 261.63, 392.0, 523.25] {
            let cycle = PluckSynth.vowel(at: note, sampleRate: 44_100)
            let level: (Int) -> Double = { k in
                let w = 2 * Double.pi * Double(k) / Double(cycle.count)
                let re = cycle.enumerated().reduce(0) { $0 + Double($1.element) * cos(w * Double($1.offset)) }
                let im = cycle.enumerated().reduce(0) { $0 + Double($1.element) * sin(w * Double($1.offset)) }
                return re * re + im * im
            }
            for harmonic in 2...6 {
                XCTAssertLessThan(10 * log10(level(harmonic) / level(1)), 6, "\(note) × \(harmonic)")
            }
        }
    }

    /// The supersaw pops: its filter opens bright at the strike and has
    /// shut within a tenth of a second, leaving the bass.
    func testTheSupersawFilterSnapsShut() {
        let x = strike(.supersaw, 220, seconds: 0.6)
        let early = Array(x[0..<2205]), late = Array(x[3308..<5513])
        let bright: ([Float]) -> Double = { self.energy($0, at: 1100) / self.energy($0, at: 110) }
        XCTAssertGreaterThan(bright(early), 3 * bright(late))
    }

    /// The supersaw lets go quickly, so a run of bass notes doesn't pile up:
    /// at least 20 dB down 0.25 s after the strike, but not cut dead.
    func testTheSupersawLetsGoQuickly() {
        for note in [261.63, 493.88] {
            let x = strike(.supersaw, note, seconds: 0.35)
            XCTAssertLessThan(peak(x[11_025...]), peak(x.prefix(4410)) / 10, "\(note)")
            XCTAssertGreaterThan(peak(x[4410..<6615]), peak(x.prefix(4410)) / 20, "\(note) still fading at 0.1 s")
        }
    }

    /// Eight notes at once are turned down, not clipped: two pitches sounded
    /// together leave nothing at the pitch their clipping would add.
    func testAFullChordStaysClean() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .tongueDrum)
        for _ in 0..<4 { synth.pluck(440); synth.pluck(550) }
        _ = render(&synth, seconds: 0.1)
        let x = render(&synth, seconds: 0.2)
        XCTAssertLessThan(peak(x), 1)
        XCTAssertLessThan(energy(x, at: 330), energy(x, at: 440) / 10_000)
    }

    /// The limiter turns down ahead of a peak, not on it: in a run of Aahs
    /// loud enough to need it, nothing is much sharper than in one note.
    func testLimitingARunDoesNotClick() {
        let notes = PianoTuning(key: 0, scale: .major).notes
        let alone = notes.map { sharpest(strike(.aahs, $0, seconds: 0.5)) }.max()!
        var synth = PluckSynth(sampleRate: 44_100, timbre: .aahs)
        var run = [Float]()
        for note in notes + notes.reversed() {
            synth.pluck(note)
            run += render(&synth, seconds: 0.25)
        }
        XCTAssertGreaterThan(peak(run), 0.85, "loud enough to limit")
        XCTAssertLessThan(peak(run), 0.95)
        XCTAssertLessThan(sharpest(run), 3 * alone)
    }

    /// A ninth note fades the oldest out rather than cutting it dead, which
    /// clicks: the wave bends no more sharply than it already did.
    func testTakingARingingVoiceDoesNotClick() {
        let bend: ([Float]) -> Float = { x in
            (1..<(x.count - 1)).map { abs(x[$0 + 1] - 2 * x[$0] + x[$0 - 1]) }.max()!
        }
        var synth = PluckSynth(sampleRate: 44_100, timbre: .tongueDrum)
        var x = [Float]()
        for note in 0..<9 {
            synth.pluck(262 + 30 * Double(note))
            x += render(&synth, seconds: 0.1)
        }
        XCTAssertLessThan(bend(Array(x[35_277..<35_720])), 2 * bend(Array(x[30_870..<35_277])))
    }

    /// Aahs in a run don't pile up: a note is 15 dB down 1.4 s after it swells.
    func testAahsMakeRoomForTheNextNote() {
        let x = strike(.aahs, 262, seconds: 1.8)
        XCTAssertLessThan(peak(x[70_560...]), peak(x.prefix(17_640)) / 5.6)
    }

    /// Random gives each note one of the instruments, at the note's pitch,
    /// and sooner or later all of them.
    func testRandomPicksAnInstrumentPerNote() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .random)
        var heard = Set<PluckSynth.Timbre>()
        for index in 0..<60 {
            synth.silence()
            let note = PianoTuning(key: 0, scale: .major).notes[index % 7]
            synth.pluck(note)
            XCTAssertEqual(synth.sounding, [note])
            heard.formUnion(synth.soundingTimbres)
        }
        XCTAssertEqual(heard, Set(PluckSynth.Timbre.instruments))
        XCTAssertFalse(PluckSynth.Timbre.instruments.contains(.random))
    }

    /// Random mixes instruments note to note without clipping.
    func testRandomStaysInRange() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .random)
        for frequency in PianoTuning(key: 0, scale: .major).notes + PianoTuning(key: 0, scale: .major).notes {
            synth.pluck(frequency)
            XCTAssertLessThanOrEqual(peak(render(&synth, seconds: 0.01)), 1)
        }
    }

    func testTheNewSoundsAreNamed() {
        XCTAssertEqual(PluckSynth.Timbre.allCases.map(\.name),
                       ["Balafon", "Kalimba", "Tongue Drum", "808", "Aahs", "FM Synth", "Supersaw", "Pipe Organ", "Rock Organ", "Random"])
    }

    // MARK: organs (#1956)

    private func strikeStereo(_ timbre: PluckSynth.Timbre, _ note: Double = 262, seconds: Double) -> [SIMD2<Float>] {
        var synth = PluckSynth(sampleRate: 44_100, timbre: timbre)
        synth.pluck(note)
        return stereo(&synth, seconds: seconds)
    }

    /// Loudness every 10 ms, in dB, over 20 ms.
    private func levels(_ x: [Float]) -> [Double] {
        stride(from: 0, to: x.count - 882, by: 441).map { start in
            10 * log10(x[start..<(start + 882)].reduce(1e-12) { $0 + Double($1 * $1) } / 882)
        }
    }

    private func spread(_ x: some Collection<Double>) -> Double { x.max()! - x.min()! }

    /// Only the Leslie is in stereo, in Random's mix too: everything else
    /// stays dead centre.
    func testOnlyTheRockOrganMovesBetweenTheSpeakers() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .random)
        var heard = Set<PluckSynth.Timbre>()
        for _ in 0..<60 {
            synth.silence()
            synth.pluck(262)
            let timbre = synth.soundingTimbres[0]
            guard heard.insert(timbre).inserted else { continue }
            let apart = stereo(&synth, seconds: 0.1).map { abs($0.x - $0.y) }.max()!
            if timbre == .rockOrgan {
                XCTAssertGreaterThan(apart, 0.05)
            } else {
                XCTAssertEqual(apart, 0, "\(timbre)")
            }
        }
        XCTAssertEqual(heard, Set(PluckSynth.Timbre.instruments))
    }

    /// The Leslie turns fast enough to swing each way within one held note,
    /// and still wobbles when a mono speaker adds both sides together.
    func testTheLeslieSwingsFromSideToSide() {
        for note in PianoTuning(key: 0, scale: .major).notes {
            let x = strikeStereo(.rockOrgan, note, seconds: 0.5)
            let left = levels(x.map(\.x)), right = levels(x.map(\.y))
            let pan = zip(left, right).map { $0 - $1 }.dropFirst(5)
            XCTAssertGreaterThan(pan.max()!, 1.5, "\(note) leans left")
            XCTAssertLessThan(pan.min()!, -1.5, "\(note) leans right")
            XCTAssertGreaterThan(spread(levels(x.map { ($0.x + $0.y) / 2 }).dropFirst(20)), 2, "\(note) in mono")
        }
    }

    /// Ringing notes share one cabinet, which keeps turning: a second note
    /// starts where the rotors are, not back at their start.
    func testTheLeslieKeepsTurningBetweenNotes() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .rockOrgan)
        synth.pluck(262)
        let first = levels(stereo(&synth, seconds: 0.2).map(\.x))
        _ = stereo(&synth, seconds: 1.37)
        XCTAssertEqual(synth.sounding, [])
        synth.pluck(262)
        let second = levels(stereo(&synth, seconds: 0.2).map(\.x))
        XCTAssertGreaterThan(zip(first, second).dropFirst(3).map { abs($0 - $1) }.max()!, 1)
    }

    /// Pipes have no vibrato: held, they stay within a decibel or so.
    func testThePipeOrganHoldsSteady() {
        for note in PianoTuning(key: 0, scale: .major).notes {
            XCTAssertLessThan(spread(levels(strike(.pipeOrgan, note, seconds: 0.5))[12...]), 1.5, "\(note)")
        }
    }

    /// Organs hold a note for half a second, then let go: the rock organ at
    /// once, the pipes more gently.
    func testOrgansHoldThenLetGo() {
        for (timbre, gone) in [(PluckSynth.Timbre.pipeOrgan, 1.4), (.rockOrgan, 0.75)] {
            var synth = PluckSynth(sampleRate: 44_100, timbre: timbre)
            synth.pluck(262)
            let x = levels(render(&synth, seconds: 2))
            XCTAssertGreaterThan(x[40...47].max()!, x[10...30].max()! - 3, "\(timbre) holds")
            XCTAssertLessThan(x[Int(gone * 100)], x[10...30].max()! - 35, "\(timbre) lets go")
            XCTAssertEqual(synth.sounding, [], "\(timbre)")
        }
        let pipes = levels(strike(.pipeOrgan, 262, seconds: 0.8))
        XCTAssertGreaterThan(pipes[65], pipes[40] - 15, "the pipes aren't cut off")
    }

    /// The nine drawbars, 16′ to 1′, each stand clear of the gaps between
    /// them. Measured late in the hold, once the percussion, which shares the
    /// third harmonic's pitch, has died away.
    func testTheRockOrganHasNineDrawbars() {
        let x = Array(strike(.rockOrgan, 262, seconds: 0.5)[17_640...])
        let gaps = [2.5, 3.5, 7, 9].map { energy(x, at: 262 * $0) }.max()!
        for drawbar in [0.5, 1, 1.5, 2, 3, 4, 5, 6, 8] {
            XCTAssertGreaterThan(energy(x, at: 262 * drawbar), 4 * gaps, "drawbar × \(drawbar)")
        }
    }

    /// Percussion: the third harmonic is strongest as the key goes down.
    func testTheRockOrganStrikesItsThirdHarmonic() {
        let x = strike(.rockOrgan, 262, seconds: 0.5)
        let third: (ArraySlice<Float>) -> Double = { self.energy(Array($0), at: 786) / self.energy(Array($0), at: 262) }
        XCTAssertGreaterThan(third(x[441..<4851]), 2 * third(x[15_435..<19_845]))
    }

    /// The pipes speak: noise as the air starts, gone once the note is up.
    func testThePipesChiff() {
        let x = strike(.pipeOrgan, 262, seconds: 0.4)
        // Between the harmonics there is only breath.
        let breath: (ArraySlice<Float>) -> Double = { slice in
            [3200.0, 4300, 5900, 7100].reduce(0) { $0 + self.energy(Array(slice), at: $1) }
        }
        XCTAssertGreaterThan(breath(x[133..<1456]), 20 * breath(x[13_230..<14_553]))
    }

    /// A run on either organ is turned down, not clipped.
    func testOrganRunsStayInRange() {
        for timbre in [PluckSynth.Timbre.pipeOrgan, .rockOrgan] {
            var synth = PluckSynth(sampleRate: 44_100, timbre: timbre)
            var top: Float = 0
            for note in PianoTuning(key: 0, scale: .major).notes + PianoTuning(key: 0, scale: .major).notes {
                synth.pluck(note)
                top = max(top, stereo(&synth, seconds: 0.05).map { max(abs($0.x), abs($0.y)) }.max()!)
            }
            XCTAssertLessThan(top, 0.95, "\(timbre)")
        }
    }

    // MARK: one note at a time (#1960)

    /// The fourth difference: next to nothing for a smooth wave, large at a
    /// corner.
    private func sharpest(_ x: [Float]) -> Float {
        var d = x
        for _ in 0..<4 { d = zip(d.dropFirst(), d).map { $0 - $1 } }
        return peak(d)
    }

    /// C major, built once: a sung note is slow to build.
    private func built(_ timbre: PluckSynth.Timbre) -> [PluckSynth.Note] {
        PianoTuning(key: 0, scale: .major).notes.map { PluckSynth.Note($0, timbre: timbre, sampleRate: 44_100) }
    }

    /// Aahs and 808 ring long enough to blur, so a slide leaves only its last
    /// note. Every other sound rings together.
    func testOnlyAahsAnd808PlayOneNoteAtATime() {
        let notes = PianoTuning(key: 0, scale: .major).notes
        for timbre in PluckSynth.Timbre.instruments {
            var synth = PluckSynth(sampleRate: 44_100, timbre: timbre)
            for note in notes {
                synth.pluck(note)
                _ = render(&synth, seconds: 0.01)
            }
            XCTAssertEqual(synth.sounding, [.aahs, .eightOhEight].contains(timbre) ? [notes[6]] : notes, "\(timbre)")
        }
    }

    /// The last note is all that's heard, not only all that's counted.
    func testTheNoteTakenOverFallsSilent() {
        for timbre in [PluckSynth.Timbre.aahs, .eightOhEight] {
            var synth = PluckSynth(sampleRate: 44_100, timbre: timbre)
            synth.pluck(262)
            _ = render(&synth, seconds: 0.3)
            synth.pluck(440)
            _ = render(&synth, seconds: 0.1)
            let x = render(&synth, seconds: 0.3)
            XCTAssertLessThan(energy(x, at: 262), energy(x, at: 440) / 1000, "\(timbre)")
        }
    }

    /// Aahs take 0.2 s to swell in, but a new one picks up at the level the
    /// last had reached. Against the same note left to ring, as the singers
    /// drift in and out of step alike in both.
    func testAahsPickUpAtTheLastNotesLevel() {
        for note in [built(.aahs)[0], built(.aahs)[6]] {
            var ringing = PluckSynth(sampleRate: 44_100, timbre: .aahs)
            ringing.pluck(note)
            _ = render(&ringing, seconds: 0.3)
            var replayed = ringing
            replayed.pluck(note)
            let gained = zip(levels(render(&replayed, seconds: 0.2)), levels(render(&ringing, seconds: 0.2))).map { $0 - $1 }
            XCTAssertEqual(gained[0], 0, accuracy: 1, "starts where the last was")
            XCTAssertGreaterThan(gained.min()!, -0.1, "never dips")
            XCTAssertGreaterThan(gained.last!, 3, "swells again")
        }
    }

    /// Nor does a slide sink or build up: each note is about as loud as the
    /// first, however fast. Averaged over a few notes, as the singers beat.
    func testASlideOfAahsStaysLevel() {
        let notes = built(.aahs), scale = notes + notes.reversed()
        for gap in [0.06, 0.15] {
            var synth = PluckSynth(sampleRate: 44_100, timbre: .aahs)
            synth.pluck(notes[0])
            _ = render(&synth, seconds: 0.2)
            let sevens = [notes, Array(scale.suffix(7))].map { run -> Double in
                let x = run.flatMap { note -> [Float] in
                    synth.pluck(note)
                    return render(&synth, seconds: gap)
                }
                return 10 * log10(x.reduce(0) { $0 + Double($1 * $1) } / Double(x.count))
            }
            XCTAssertEqual(sevens[0], sevens[1], accuracy: 2, "every \(gap) s")
        }
    }

    /// Aahs slide to a new note, as singers do; the 808 strikes it.
    func testAahsSlideToTheirNewNote() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .aahs)
        synth.pluck(262)
        _ = render(&synth, seconds: 0.3)
        synth.pluck(524)
        let x = render(&synth, seconds: 0.2)
        let early = pitch(Array(x[132..<900]), near: 380)
        XCTAssertGreaterThan(early, 275, "on its way up")
        XCTAssertLessThan(early, 510, "not there yet")
        XCTAssertEqual(pitch(Array(x[4410...]), near: 524), 524, accuracy: 6)
    }

    /// The handover is no sharper than the notes themselves.
    func testTakingOverDoesNotClick() {
        for timbre in [PluckSynth.Timbre.aahs, .eightOhEight] {
            let notes = built(timbre)
            let alone = notes.map { note -> Float in
                var synth = PluckSynth(sampleRate: 44_100, timbre: timbre)
                synth.pluck(note)
                return sharpest(render(&synth, seconds: 0.3))
            }.max()!
            for gap in [0.013, 0.1, 0.31] {
                var synth = PluckSynth(sampleRate: 44_100, timbre: timbre)
                var run = [Float]()
                for note in notes {
                    synth.pluck(note)
                    run += render(&synth, seconds: gap)
                }
                XCTAssertLessThan(sharpest(run), 1.5 * alone, "\(timbre) every \(gap) s")
            }
        }
    }

    /// In Random, a one-at-a-time sound takes over its own last note and no
    /// other: the rest ring on until the voices run out.
    func testInRandomASoundOnlyTakesOverItsOwnNote() {
        var synth = PluckSynth(sampleRate: 44_100, timbre: .random)
        var takenOver = Set<PluckSynth.Timbre>()
        let notes = Array(zip(PianoTuning(key: 0, scale: .major).notes, built(.random)))
        for _ in 0..<60 {
            synth.silence()
            var expected: [(note: Double, timbre: PluckSynth.Timbre)] = []
            for (note, ready) in notes {
                synth.pluck(ready)
                let picked = zip(synth.sounding, synth.soundingTimbres).first { $0.0 == note }!.1
                if [.aahs, .eightOhEight].contains(picked), expected.contains(where: { $0.timbre == picked }) {
                    takenOver.insert(picked)
                    expected.removeAll { $0.timbre == picked }
                }
                expected.append((note, picked))
                XCTAssertEqual(synth.sounding.sorted(), expected.map(\.note).sorted())
                _ = synth.next()
            }
        }
        XCTAssertEqual(takenOver, [.aahs, .eightOhEight])
    }

    // MARK: settings

    func testOffInCMajorUntilSet() throws {
        let library = try Library(database: Database(path: ":memory:"))
        XCTAssertFalse(try library.thumbPiano())
        XCTAssertEqual(try library.pianoTuning(), PianoTuning(key: 0, scale: .major))
        XCTAssertEqual(try library.pianoTimbre(), .balafon)
        try library.setThumbPiano(true)
        try library.setPianoTuning(PianoTuning(key: 2, scale: .minor))
        try library.setPianoTimbre(.kalimba)
        XCTAssertTrue(try library.thumbPiano())
        XCTAssertEqual(try library.pianoTuning(), PianoTuning(key: 2, scale: .minor))
        XCTAssertEqual(try library.pianoTimbre(), .kalimba)
    }

    func testAStoredKeyOutOfRangeReadsAsC() throws {
        let library = try Library(database: Database(path: ":memory:"))
        try library.setSetting("piano_key", to: "14")
        XCTAssertEqual(try library.pianoTuning().key, 0)
    }
}
