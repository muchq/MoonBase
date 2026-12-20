import Foundation
@testable import PodcastKit
import XCTest

/// The sound machine's timer: full volume, then a minute's fade to silence, then stop.
final class SoundTimerTests: XCTestCase {
    private let start = Date(timeIntervalSinceReferenceDate: 1_000_000)

    private func at(_ seconds: TimeInterval) -> Date { start.addingTimeInterval(seconds) }

    func testFullVolumeUntilTheLastMinute() {
        let timer = SoundTimer(minutes: 15, from: start)
        XCTAssertEqual(timer.gain(at: start), 1)
        XCTAssertEqual(timer.gain(at: at(14 * 60)), 1)
    }

    func testItFadesOverTheLastMinuteToSilence() {
        let timer = SoundTimer(minutes: 15, from: start)
        let fade = (0...60).map { timer.gain(at: at(14 * 60 + Double($0))) }
        XCTAssertEqual(fade.first, 1)
        XCTAssertEqual(fade.last, 0)
        XCTAssertEqual(fade, fade.sorted(by: >), "only ever quieter")
        XCTAssertGreaterThan(fade[30], 0)
        XCTAssertLessThan(fade[30], 1)
        XCTAssertEqual(timer.gain(at: at(60 * 60)), 0, "silent after")
    }

    /// Halfway through the fade is a quarter: a straight line sounds like it drops off at the end.
    func testTheFadeFollowsACurveNotALine() {
        let timer = SoundTimer(minutes: 15, from: start)
        XCTAssertEqual(timer.gain(at: at(14 * 60 + 30)), 0.25, accuracy: 0.001)
    }

    func testRemainingCountsDown() {
        let timer = SoundTimer(minutes: 30, from: start)
        XCTAssertEqual(timer.remaining(at: at(60)), 29 * 60)
        XCTAssertEqual(timer.remaining(at: at(31 * 60)), 0)
    }

    func testTheSoundStopsAtTheTimersEnd() {
        var sound = SoundPlayback()
        sound.play()
        sound.setTimer(minutes: 15, now: start)
        XCTAssertEqual(sound.gain(at: at(60)), 1)
        XCTAssertTrue(sound.isPlaying)
        XCTAssertEqual(sound.gain(at: at(15 * 60)), 0)
        XCTAssertFalse(sound.isPlaying)
        XCTAssertNil(sound.timer)
    }

    /// Suspended past the end, the first look stops it.
    func testALateLookStillStopsIt() {
        var sound = SoundPlayback()
        sound.play()
        sound.setTimer(minutes: 15, now: start)
        XCTAssertEqual(sound.gain(at: at(3 * 60 * 60)), 0)
        XCTAssertFalse(sound.isPlaying)
    }

    func testStoppingByHandCancelsTheTimer() {
        var sound = SoundPlayback()
        sound.play()
        sound.setTimer(minutes: 15, now: start)
        sound.stop()
        XCTAssertNil(sound.timer)
        sound.play()
        XCTAssertEqual(sound.gain(at: at(15 * 60)), 1, "no timer left to end it")
        XCTAssertTrue(sound.isPlaying)
    }

    @MainActor
    func testResumeChecksTheTimerBeforeStartingTheEngine() async {
        let output = RecordingOutput()
        var now = start
        let sound = SoundMachine(mix: SoundMix([.pink: 0.5]), output: output, now: { now })
        sound.play()
        sound.setTimer(minutes: 15)
        XCTAssertEqual(output.starts, [1])

        // No timer ticks while suspended. A short call resumes mid-fade.
        sound.interruptionBegan()
        now = at(14 * 60 + 30)
        sound.interruptionEnded(shouldResume: true)
        XCTAssertEqual(output.starts, [1, 0.25])

        // A second call ends past the deadline. Even a brief restart is a bug.
        sound.interruptionBegan()
        now = at(16 * 60)
        sound.interruptionEnded(shouldResume: true)
        XCTAssertEqual(output.starts.count, 2)
        XCTAssertFalse(sound.isPlaying)
        XCTAssertNil(sound.timer)
    }

    func testAnInterruptionKeepsTheTimer() {
        var sound = SoundPlayback()
        sound.play()
        sound.setTimer(minutes: 15, now: start)
        sound.interruptionBegan()
        sound.interruptionEnded(shouldResume: true)
        XCTAssertEqual(sound.timer, SoundTimer(minutes: 15, from: start))
    }

    func testTurningTheTimerOffMidFadeRestoresFullVolume() {
        var sound = SoundPlayback()
        sound.play()
        sound.setTimer(minutes: 15, now: start)
        XCTAssertLessThan(sound.gain(at: at(14 * 60 + 30)), 1)
        sound.setTimer(minutes: nil, now: at(14 * 60 + 30))
        XCTAssertEqual(sound.gain(at: at(14 * 60 + 31)), 1)
        XCTAssertEqual(sound.gain(at: at(15 * 60)), 1)
        XCTAssertTrue(sound.isPlaying)
    }

    func testWithoutATimerItPlaysOnAtFullVolume() {
        var sound = SoundPlayback()
        sound.play()
        XCTAssertEqual(sound.gain(at: at(24 * 60 * 60)), 1)
        XCTAssertTrue(sound.isPlaying)
    }
}

@MainActor
private final class RecordingOutput: SoundOutput {
    var configurationChanged: (() -> Void)?
    private var gain: Float = 1
    private(set) var starts: [Float] = []

    func apply(_ mix: SoundMix) {}
    func setGain(_ gain: Float) { self.gain = gain }
    func start() { starts.append(gain) }
    func pause() {}
}

final class QueuedSoundTests: PlayerFixture {
    @MainActor
    func testEpisodeHandsOffToPresetOnceAndKeepsFollowingEpisode() async throws {
        var clock = Date()
        let sound = QueuedSound(library: library, output: RecordingOutput(), now: { clock })
        let item = try XCTUnwrap(TimedMix(SoundMix([.pink: 0.4]), duration: 60))
        var ends = 0
        sound.finished = { ends += 1 }
        try player.play(a)
        player.playLast(b)
        player.enqueueSound(item, next: true)
        XCTAssertEqual(makePlayer().pending, [.sound(item), .episode(b.id)])
        player.didFinish(playSound: {
            XCTAssertEqual(self.player.pending.first, .sound($0), "mix stays queued until play starts")
            sound.play($0)
        })
        XCTAssertTrue(sound.isPlaying)
        XCTAssertEqual(player.pending, [.episode(b.id)])
        clock += 20
        sound.interruptionBegan()
        clock += 100
        sound.interruptionEnded(shouldResume: false)
        XCTAssertFalse(sound.isPlaying, "iOS said not to resume")
        XCTAssertEqual(sound.remaining, 40)
        sound.resume()
        XCTAssertEqual(sound.remaining, 40)
        clock += 40
        sound.tick()
        sound.tick()
        XCTAssertEqual(ends, 1)
        XCTAssertNil(sound.current)
        XCTAssertEqual(player.nextQueued(music: nil), .episode(b.id))
    }

    @MainActor
    func testPlayLastAppendsBehindAnExistingEpisode() throws {
        let item = try XCTUnwrap(TimedMix(SoundMix([.brown: 0.5]), duration: 15 * 60))
        try player.play(a)
        player.playLast(b)
        player.enqueueSound(item, next: false)
        XCTAssertEqual(player.pending, [.episode(b.id), .sound(item)])
        XCTAssertEqual(item.duration, 900)
    }

    @MainActor
    func testResumeAfterSpentSleepTimerKeepsPlaying() async throws {
        var clock = Date()
        var sleepLeft: TimeInterval? = 0
        let sound = QueuedSound(library: library, output: RecordingOutput(), now: { clock })
        sound.sleepExpired = {
            guard sleepLeft == 0 else { return false }
            sleepLeft = nil
            return true
        }
        let item = try XCTUnwrap(TimedMix(SoundMix([.white: 1]), duration: 60))
        sound.play(item)
        sound.pause()
        XCTAssertNil(sleepLeft)
        sleepLeft = 0
        sound.resume()
        XCTAssertTrue(sound.isPlaying)
        XCTAssertNil(sleepLeft)
        clock += 5
        sound.tick()
        XCTAssertTrue(sound.isPlaying)
        XCTAssertEqual(sound.remaining, 55, accuracy: 0.01)
        let restored = QueuedSound(library: library, output: RecordingOutput())
        XCTAssertEqual(restored.remaining, 55, accuracy: 0.01)
    }

    @MainActor
    func testSleepAndPauseKeepTheRemainingMixAcrossLaunches() async throws {
        var clock = Date()
        let sound = QueuedSound(library: library, output: RecordingOutput(), now: { clock })
        let item = try XCTUnwrap(TimedMix(SoundMix([.white: 1]), duration: 60))
        try player.play(a)
        player.enqueueSound(item, next: false)
        player.sleepAtEndOfEpisode()
        player.didFinish(playSound: { _ in XCTFail("End of episode must not start sound") })
        XCTAssertEqual(player.pending, [.sound(item)])
        sound.play(item)
        sound.sleepExpired = { true }
        clock += 15
        sound.tick()
        XCTAssertFalse(sound.isPlaying)
        let restored = QueuedSound(library: library, output: RecordingOutput())
        XCTAssertEqual(restored.remaining, 45)
        XCTAssertEqual(restored.current, item)
        XCTAssertFalse(restored.isPlaying)
        restored.stop()
        XCTAssertNil(QueuedSound(library: library, output: RecordingOutput()).current)
    }
}
