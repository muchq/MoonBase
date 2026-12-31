@testable import PodcastKit
import XCTest

/// The sound machine and queued sounds are made at launch; their audio isn't.
final class LazySoundOutputTests: XCTestCase {
    @MainActor private final class Output: SoundOutput {
        var configurationChanged: (() -> Void)?
        var calls: [String] = []
        var failure: Error?
        func apply(_ mix: SoundMix) { calls.append("pink \(mix.level(.pink))") }
        func setGain(_ gain: Float) { calls.append("gain \(gain)") }
        func start() throws {
            calls.append("start")
            if let failure { throw failure }
        }
        func pause() { calls.append("pause") }
    }

    private struct NoAudio: Error {}

    /// Counts the outputs its lazy one makes.
    @MainActor private final class Studio {
        var made: [Output] = []
        var failure: Error?
        private(set) var output: LazySoundOutput!

        init() {
            output = LazySoundOutput { [unowned self] in
                let new = Output()
                new.failure = failure
                made.append(new)
                return new
            }
        }
    }

    @MainActor func testLaunchingMakesNoAudio() async throws {
        let studio = Studio()
        let machine = SoundMachine(mix: SoundMix(), output: studio.output)
        machine.mix = SoundMix([.pink: 0.5])
        machine.setTimer(minutes: 5)
        machine.setTimer(minutes: nil)
        machine.stop()
        _ = QueuedSound(library: try Library(database: Database(path: ":memory:")), output: studio.output)
        XCTAssertEqual(studio.made.count, 0)
    }

    @MainActor func testTheFirstPlayHasTheMixAndVolumeSetBefore() async {
        let studio = Studio()
        studio.output.apply(SoundMix([.pink: 0.5]))
        studio.output.setGain(0.25)
        try? studio.output.start()
        XCTAssertEqual(studio.made.first?.calls, ["pink 0.5", "gain 0.25", "start"])
    }

    @MainActor func testItIsMadeOnceAndFollowsLaterChanges() async {
        let studio = Studio()
        let machine = SoundMachine(mix: SoundMix([.pink: 0.5]), output: studio.output)
        machine.play()
        machine.mix = SoundMix([.pink: 0.75])
        machine.stop()
        machine.play()
        XCTAssertEqual(studio.made.count, 1)
        XCTAssertEqual(studio.made.first?.calls.filter { $0.hasPrefix("pink") }, ["pink 0.5", "pink 0.75"])
        XCTAssertEqual(studio.made.first?.calls.filter { ["start", "pause"].contains($0) }, ["start", "pause", "start"])
    }

    /// Headphones coming out stop the engine; the machine starts it again.
    @MainActor func testARouteChangeRestartsIt() async {
        let studio = Studio()
        let machine = SoundMachine(mix: SoundMix([.pink: 0.5]), output: studio.output)
        machine.play()
        studio.made.first?.configurationChanged?()
        XCTAssertEqual(studio.made.first?.calls.filter { $0 == "start" }.count, 2)
    }

    @MainActor func testAFailedStartIsReported() async {
        let studio = Studio()
        studio.failure = NoAudio()
        let machine = SoundMachine(mix: SoundMix([.pink: 0.5]), output: studio.output)
        machine.play()
        XCTAssertFalse(machine.isPlaying)
        XCTAssertNotNil(machine.failure)
    }
}
