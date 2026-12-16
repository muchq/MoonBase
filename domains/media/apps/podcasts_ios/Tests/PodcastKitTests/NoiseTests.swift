@testable import PodcastKit
import XCTest

/// The sound machine's noise, told apart by how fast it moves: the more of
/// its power is low-pitched, the less one sample differs from the next.
final class NoiseTests: XCTestCase {
    private func samples(_ color: NoiseColor, count: Int = 48_000) -> [Float] {
        var generator = NoiseGenerator(color: color)
        return (0..<count).map { _ in generator.next() }
    }

    /// Mean squared step between samples, over mean square: 2 for white noise.
    private func roughness(_ x: [Float]) -> Double {
        let power = x.reduce(0.0) { $0 + Double($1 * $1) } / Double(x.count)
        let steps = zip(x.dropFirst(), x).reduce(0.0) { $0 + Double(($1.0 - $1.1) * ($1.0 - $1.1)) } / Double(x.count - 1)
        return steps / power
    }

    private func rms(_ x: [Float]) -> Double { (x.reduce(0.0) { $0 + Double($1 * $1) } / Double(x.count)).squareRoot() }

    func testWhiteNoiseIsEvenAtEveryPitch() {
        XCTAssertEqual(roughness(samples(.white)), 2, accuracy: 0.1)
    }

    func testPinkIsLowerThanWhiteAndBrownLowerStill() {
        let white = roughness(samples(.white)), pink = roughness(samples(.pink)), brown = roughness(samples(.brown))
        XCTAssertLessThan(pink, white / 2, "pink")
        XCTAssertLessThan(brown, pink / 5, "brown")
    }

    /// Audible, and never clipping.
    func testEveryColorIsAudibleAndInRange() {
        for color in NoiseColor.allCases {
            let x = samples(color)
            // Output is clamped, so a clipped sample reads as exactly ±1.
            XCTAssertFalse(x.contains { abs($0) >= 1 }, "\(color) clips")
            XCTAssertGreaterThan(rms(x), 0.05, "\(color) is near silent")
            XCTAssertLessThan(rms(x), 0.5, "\(color) is too hot to mix")
        }
    }

    /// Brown noise is a running sum; left alone it wanders off to one side.
    func testBrownNoiseDoesNotDrift() {
        let x = samples(.brown, count: 480_000)
        let mean = x.reduce(0.0) { $0 + Double($1) } / Double(x.count)
        XCTAssertEqual(mean, 0, accuracy: 0.05)
    }

    func testTheSameSeedMakesTheSameNoise() {
        XCTAssertEqual(samples(.pink, count: 100), samples(.pink, count: 100))
    }
}

/// The mix: a level per color, kept between launches.
final class SoundMixTests: XCTestCase {
    private var library: Library!

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
    }

    func testTheMixStartsSilent() throws {
        XCTAssertTrue(try library.soundMix().isSilent)
    }

    func testAMixIsKept() throws {
        var mix = SoundMix()
        mix.set(.pink, to: 0.6)
        mix.set(.brown, to: 0.25)
        try library.setSoundMix(mix)
        let kept = try library.soundMix()
        XCTAssertEqual(kept.level(.pink), 0.6)
        XCTAssertEqual(kept.level(.brown), 0.25)
        XCTAssertEqual(kept.level(.white), 0)
        XCTAssertFalse(kept.isSilent)
    }

    func testALevelThatIsNotFiniteIsOff() {
        var mix = SoundMix()
        mix.set(.white, to: .nan)
        mix.set(.pink, to: .infinity)
        XCTAssertEqual(mix.level(.white), 0)
        XCTAssertEqual(mix.level(.pink), 0)
        XCTAssertTrue(mix.isSilent)
    }

    func testLevelsStayBetweenOffAndFull() {
        var mix = SoundMix()
        mix.set(.white, to: 3)
        mix.set(.pink, to: -1)
        XCTAssertEqual(mix.level(.white), 1)
        XCTAssertEqual(mix.level(.pink), 0)
    }

    /// A color saved by a newer version, or a mangled level, is skipped.
    func testAnUnreadableLevelIsSkipped() throws {
        try library.setSetting("sound_mix", to: "pink=0.5,violet=0.4,brown=loud")
        let mix = try library.soundMix()
        XCTAssertEqual(mix.level(.pink), 0.5)
        XCTAssertEqual(mix.level(.brown), 0)
    }
}
