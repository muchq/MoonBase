import XCTest
@testable import PodcastKit

/// A call, Siri or an alarm takes the audio; iOS stops the player under us.
final class InterruptionTests: PlayerFixture {
    func testACallShowsPlaybackPausedAndKeepsThePosition() throws {
        try player.play(a)
        engine.currentTime = 600
        player.interruptionBegan()
        XCTAssertFalse(player.isPlaying)
        XCTAssertEqual(try library.episode(id: a.id)?.position, 600)
    }

    func testPlaybackResumesWhenTheCallEnds() throws {
        try player.play(a)
        player.interruptionBegan()
        XCTAssertNil(engine.playingRate)
        player.interruptionEnded(shouldResume: true)
        XCTAssertTrue(player.isPlaying)
        XCTAssertEqual(engine.playingRate, player.speed)
    }

    /// iOS says not to when the other app keeps the audio, e.g. music started.
    func testWithoutLeaveToResumeItStaysPaused() throws {
        try player.play(a)
        player.interruptionBegan()
        player.interruptionEnded(shouldResume: false)
        XCTAssertFalse(player.isPlaying)
        XCTAssertNil(engine.playingRate)
    }

    func testACallWhilePausedDoesNotStartPlayback() throws {
        try player.play(a)
        player.pause()
        player.interruptionBegan()
        player.interruptionEnded(shouldResume: true)
        XCTAssertFalse(player.isPlaying)
        XCTAssertNil(engine.playingRate)
    }

    /// Paused by hand during the call: the call ending doesn't override that.
    func testPausedByHandDuringTheCallStaysPaused() throws {
        try player.play(a)
        player.interruptionBegan()
        player.togglePlayPause()
        player.togglePlayPause()
        player.interruptionEnded(shouldResume: true)
        XCTAssertFalse(player.isPlaying)
    }

    /// One call doesn't resume after the next.
    func testAResumeIsUsedOnce() throws {
        try player.play(a)
        player.interruptionBegan()
        player.interruptionEnded(shouldResume: true)
        player.pause()
        player.interruptionEnded(shouldResume: true)
        XCTAssertFalse(player.isPlaying)
    }

    /// iOS said no; a later "ended" doesn't take it back.
    func testADeclinedResumeIsNotTakenLater() throws {
        try player.play(a)
        player.interruptionBegan()
        player.interruptionEnded(shouldResume: false)
        player.interruptionEnded(shouldResume: true)
        XCTAssertFalse(player.isPlaying)
    }

    /// Asleep before the call ended: the call doesn't wake it.
    func testATimerThatRanOutDuringTheCallKeepsItAsleep() throws {
        try player.play(a)
        player.setSleepTimer(minutes: 5)
        player.interruptionBegan()
        now += 6 * 60
        player.interruptionEnded(shouldResume: true)
        XCTAssertFalse(player.isPlaying)
        XCTAssertNil(engine.playingRate)
        XCTAssertNil(player.sleepTimer)
    }

    func testAnEpisodeThatEndsDuringTheCallIsNotResumed() throws {
        try player.play(a)
        player.interruptionBegan()
        try player.play(b)
        player.didFinish()
        engine.playingRate = nil
        player.interruptionEnded(shouldResume: true)
        XCTAssertFalse(player.isPlaying)
        XCTAssertNil(engine.playingRate)
    }
}
