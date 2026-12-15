import XCTest
@testable import PodcastKit

final class SleepTimerTests: PlayerFixture {
    func testTheOffersAreFifteenAndThirtyMinutesFiveAndTheEpisodesEnd() {
        XCTAssertEqual(SleepTimer.minutes, [5, 15, 30])
    }

    func testPlaybackPausesOnceTheTimeIsUp() throws {
        try player.play(a)
        player.setSleepTimer(minutes: 15)
        now += 14 * 60 + 59
        player.tick()
        XCTAssertTrue(player.isPlaying)
        XCTAssertEqual(player.sleepRemaining, 1)
        now += 1
        engine.currentTime = 900
        player.tick()
        XCTAssertFalse(player.isPlaying)
        XCTAssertNil(player.sleepTimer, "a timer goes off once")
        XCTAssertEqual(try library.episode(id: a.id)?.position, 900, "where it stopped is kept")
    }

    /// Paused by hand and played again after the time: not straight back to sleep.
    func testATimerThatRanOutWhilePausedIsForgottenOnPlay() throws {
        try player.play(a)
        player.setSleepTimer(minutes: 5)
        player.pause()
        now += 6 * 60
        player.togglePlayPause()
        XCTAssertNil(player.sleepTimer)
        player.tick()
        XCTAssertTrue(player.isPlaying)
    }

    func testEndOfEpisodeStopsInsteadOfPlayingWhatIsNext() throws {
        try player.play(a)
        player.playLast(b)
        player.sleepAtEndOfEpisode()
        player.didFinish()
        XCTAssertEqual(player.current?.id, b.id, "what's next waits in the player for the morning")
        XCTAssertFalse(player.isPlaying)
        XCTAssertNil(player.sleepTimer)
        XCTAssertEqual(try upNextTitles(), [])
    }

    /// Waiting paused, it is still the one to keep offline.
    func testWhatWaitsForTheMorningIsHandedOnAsPlayed() throws {
        var handed: [Int64] = []
        player.played = { handed.append($0.id) }
        try player.play(a)
        player.playLast(b)
        player.sleepAtEndOfEpisode()
        player.didFinish()
        XCTAssertEqual(handed, [a.id, b.id])
    }

    func testEndOfEpisodeDoesNotStopMidEpisode() throws {
        try player.play(a)
        player.sleepAtEndOfEpisode()
        now += 10 * 3600
        player.tick()
        XCTAssertTrue(player.isPlaying)
        XCTAssertNil(player.sleepRemaining)
    }

    func testCancelling() throws {
        try player.play(a)
        player.setSleepTimer(minutes: 5)
        player.cancelSleepTimer()
        now += 600
        player.tick()
        XCTAssertTrue(player.isPlaying)
    }

    /// Also pauses an episode already marked played in its last 30 seconds.
    func testTheTimerStillFiresInAnEpisodesLastSeconds() throws {
        try player.play(a)
        player.setSleepTimer(minutes: 5)
        engine.currentTime = 3590
        player.tick()
        XCTAssertTrue(try library.episode(id: a.id)!.isPlayed)
        now += 300
        player.tick()
        XCTAssertFalse(player.isPlaying)
    }

    func testATimedSleepStillPlaysWhatIsNext() throws {
        try player.play(a)
        player.playLast(b)
        player.setSleepTimer(minutes: 15)
        player.didFinish()
        XCTAssertEqual(player.current?.id, b.id)
        XCTAssertTrue(player.isPlaying)
        XCTAssertNotNil(player.sleepRemaining)
    }

    /// No tick comes while paused, so pausing is when a spent timer goes.
    func testPausingAfterTheTimeForgetsTheTimer() throws {
        try player.play(a)
        player.setSleepTimer(minutes: 5)
        now += 301
        player.pause()
        XCTAssertNil(player.sleepTimer)
    }

    /// The timer and the end of the media can land together: the end does not
    /// wake what the timer put to sleep.
    func testTheEndArrivingJustAfterATimedSleepStaysAsleep() throws {
        try player.play(a)
        player.playLast(b)
        player.setSleepTimer(minutes: 5)
        now += 300
        engine.currentTime = 3600
        player.tick()
        player.didFinish()
        XCTAssertEqual(player.current?.id, b.id)
        XCTAssertFalse(player.isPlaying)
        XCTAssertEqual(try upNextTitles(), [])
    }

    /// Marked played in its last seconds, but not over: play carries on.
    func testPlayInAnEpisodesLastSecondsResumesIt() throws {
        try player.play(a)
        player.playLast(b)
        player.sleepAtEndOfEpisode()
        engine.currentTime = 3590
        player.tick()
        player.pause()
        engine.loaded = nil
        player.togglePlayPause()
        XCTAssertEqual(player.current?.id, a.id)
        XCTAssertNil(engine.loaded, "not reloaded from the start")
        XCTAssertTrue(player.isPlaying)
        XCTAssertEqual(player.sleepTimer, .endOfEpisode)
        XCTAssertEqual(try upNextTitles(), ["b"])
    }

    func testTheNextEpisodesLastSecondsAreNotTakenForTheEnd() throws {
        try player.play(a)
        player.didFinish()
        try player.play(b)
        player.playLast(c)
        engine.currentTime = 3590
        player.tick()
        player.pause()
        player.togglePlayPause()
        XCTAssertEqual(player.current?.id, b.id)
    }

    func testUnloadingCancelsTheTimer() throws {
        try player.play(a)
        player.setSleepTimer(minutes: 30)
        player.unload()
        XCTAssertNil(player.sleepTimer)
    }
}
