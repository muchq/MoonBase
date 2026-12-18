import XCTest
@testable import PodcastKit

final class FakeEngine: AudioEngine {
    var loaded: (URL, TimeInterval)?
    var playingRate: Float?
    var currentTime: TimeInterval = 0
    var duration: TimeInterval?

    func load(_ url: URL, at position: TimeInterval) {
        loaded = (url, position)
        currentTime = position
        playingRate = nil
    }
    func play(rate: Float) { playingRate = rate }
    func pause() { playingRate = nil }
    func seek(to position: TimeInterval) { currentTime = position }
}

final class PlaybackRulesTests: XCTestCase {
    func testFinishedNearTheEnd() {
        XCTAssertFalse(PlaybackRules.isFinished(position: 3569, duration: 3600))
        XCTAssertTrue(PlaybackRules.isFinished(position: 3570, duration: 3600))
        // Short episodes use 5% rather than 30 seconds.
        XCTAssertFalse(PlaybackRules.isFinished(position: 100, duration: 120))
        XCTAssertTrue(PlaybackRules.isFinished(position: 114, duration: 120))
    }

    func testNothingIsFinishedWithoutADuration() {
        XCTAssertFalse(PlaybackRules.isFinished(position: 1_000_000, duration: nil))
        XCTAssertFalse(PlaybackRules.isFinished(position: 0, duration: 0))
    }

    func testSpeedsCycleAndWrap() {
        XCTAssertEqual(PlaybackRules.nextSpeed(after: 1.0), 1.2)
        XCTAssertEqual(PlaybackRules.nextSpeed(after: PlaybackRules.speeds.last!), PlaybackRules.speeds.first!)
        XCTAssertEqual(PlaybackRules.nextSpeed(after: 1.1), 1.2, "an off-list speed moves to the next one up")
    }
}

final class PlayerTests: XCTestCase {
    private var library: Library!
    private var engine: FakeEngine!
    private var player: Player!
    private var a: Episode!
    private var b: Episode!
    private let now = Date(timeIntervalSince1970: 1_800_000_000)

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
        let id = try library.addPodcast(feedURL: URL(string: "https://x.test/f")!, title: nil)
        let eps = ["a", "b"].map {
            ParsedEpisode(guid: $0, title: $0, summary: nil, audioURL: URL(string: "https://x.test/\($0).mp3")!,
                          audioType: nil, audioLength: nil, duration: 3600, publishedAt: nil, artworkURL: nil, transcripts: [])
        }
        try library.apply(ParsedFeed(title: "S", episodes: eps), to: id, validators: Validators(), at: now)
        let stored = try library.episodes(podcastID: id)
        a = stored.first { $0.guid == "a" }
        b = stored.first { $0.guid == "b" }
        engine = FakeEngine()
        let now = self.now
        player = Player(library: library, engine: engine, now: { now })
    }

    func testPlayResumesFromTheSavedPosition() throws {
        try library.savePosition(120, episodeID: a.id)
        try player.play(a)
        XCTAssertEqual(engine.loaded?.0, a.audioURL)
        XCTAssertEqual(engine.loaded?.1, 120)
        XCTAssertEqual(engine.playingRate, 1.0)
        XCTAssertTrue(player.isPlaying)
        XCTAssertEqual(player.current?.id, a.id)
    }

    /// A transcript or search hit: play there, without reloading what is
    /// already current.
    func testPlayFromAPosition() throws {
        try player.play(a, from: 300)
        XCTAssertEqual(engine.loaded?.0, a.audioURL)
        XCTAssertEqual(engine.currentTime, 300)
        player.pause()
        engine.loaded = nil
        try player.play(a, from: 30)
        XCTAssertNil(engine.loaded, "no reload")
        XCTAssertEqual(engine.currentTime, 30)
        XCTAssertTrue(player.isPlaying)
        try player.setPlayed(true, episodeID: b.id)
        try player.play(b, from: 50)
        XCTAssertEqual(engine.loaded?.0, b.audioURL)
        XCTAssertEqual(engine.currentTime, 50, "a played episode starts where asked, not over")
        try library.savePosition(300, episodeID: a.id)
        try player.play(a, from: 0)
        XCTAssertEqual(engine.currentTime, 0, "the first line is at the start, not where it was left")
    }

    func testPlayingATranscriptSearchHit() throws {
        let hit = TranscriptHit(episodeID: b.id, podcastID: b.podcastID, episodeTitle: "b", podcastTitle: "S", start: 42, text: "x")
        try player.play(hit)
        XCTAssertEqual(player.current?.id, b.id)
        XCTAssertEqual(engine.currentTime, 42)
        let gone = TranscriptHit(episodeID: 999, podcastID: 1, episodeTitle: "", podcastTitle: "", start: 1, text: "")
        try player.play(gone)
        XCTAssertEqual(player.current?.id, b.id, "a hit whose episode is gone plays nothing")
    }

    /// A transcript highlights only while its own episode is the current one.
    func testTheCurrentCueIsOnlyForTheCurrentEpisode() throws {
        let transcript = Transcript(episodeID: a.id, source: .publisher,
                                    cues: [Cue(start: 0, end: 5, text: "x"), Cue(start: 10, end: 15, text: "y")])
        XCTAssertNil(player.cueIndex(in: transcript), "nothing playing")
        try player.play(a, from: 12)
        XCTAssertEqual(player.cueIndex(in: transcript), 1)
        try player.play(b)
        XCTAssertNil(player.cueIndex(in: transcript))
    }

    func testPlayLoadsWhatTheSourceResolves() throws {
        let local = URL(fileURLWithPath: "/downloads/1.mp3")
        player.source = { _ in local }
        try player.play(a)
        XCTAssertEqual(engine.loaded?.0, local)
    }

    func testReloadSourceKeepsPositionAndPlayState() throws {
        try player.play(a)
        engine.currentTime = 321
        let local = URL(fileURLWithPath: "/downloads/1.mp3")
        player.source = { _ in local }
        player.reloadSource()
        XCTAssertEqual(engine.loaded?.0, local)
        XCTAssertEqual(engine.loaded?.1, 321)
        XCTAssertEqual(engine.playingRate, 1.0)

        player.pause()
        player.source = { $0.audioURL }
        player.reloadSource()
        XCTAssertEqual(engine.loaded?.0, a.audioURL)
        XCTAssertNil(engine.playingRate, "a paused episode stays paused")
    }

    func testReloadSourceIsANoOpWhenTheSourceIsUnchanged() throws {
        try player.play(a)
        engine.loaded = nil
        player.reloadSource()
        XCTAssertNil(engine.loaded, "a streaming episode is not rebuffered")
    }

    func testReloadSourceWithNothingLoadedDoesNothing() {
        player.reloadSource()
        XCTAssertNil(engine.loaded)
    }

    func testPlayUsesTheStoredPositionNotTheCallersCopy() throws {
        let stale = a!
        try library.savePosition(300, episodeID: a.id)
        try player.play(stale)
        XCTAssertEqual(engine.loaded?.1, 300)
    }

    func testPlayedEpisodeStartsOver() throws {
        try library.setPlayed(at: now, episodeID: a.id)
        try player.play(a)
        XCTAssertEqual(engine.loaded?.1, 0)
    }

    func testPlayingTheCurrentEpisodeAgainDoesNotReload() throws {
        try player.play(a)
        engine.currentTime = 500
        player.pause()
        engine.loaded = nil
        try player.play(a)
        XCTAssertNil(engine.loaded)
        XCTAssertTrue(player.isPlaying)
    }

    func testSwitchingEpisodesSavesThePreviousPosition() throws {
        try player.play(a)
        engine.currentTime = 777
        try player.play(b)
        XCTAssertEqual(try library.episode(id: a.id)?.position, 777)
        XCTAssertEqual(engine.loaded?.0, b.audioURL)
    }

    func testPauseSavesPosition() throws {
        try player.play(a)
        engine.currentTime = 42
        player.pause()
        XCTAssertFalse(player.isPlaying)
        XCTAssertNil(engine.playingRate)
        XCTAssertEqual(try library.episode(id: a.id)?.position, 42)
    }

    func testToggleWithNothingLoadedDoesNothing() {
        player.togglePlayPause()
        XCTAssertFalse(player.isPlaying)
        XCTAssertNil(engine.playingRate)
    }

    func testSkipClampsToTheEpisode() throws {
        engine.duration = 3600
        try player.play(a)
        player.skip(by: -30)
        XCTAssertEqual(engine.currentTime, 0)
        engine.currentTime = 3590
        player.skip(by: 30)
        XCTAssertEqual(engine.currentTime, 3600)
    }

    func testSkipFallsBackToTheFeedDurationUntilTheMediaReportsOne() throws {
        engine.duration = nil
        try player.play(a)
        engine.currentTime = 3590
        player.skip(by: 30)
        XCTAssertEqual(engine.currentTime, 3600)
    }

    func testSeekGoesToAnAbsolutePositionWithinTheEpisode() throws {
        engine.duration = 3600
        try player.play(a)
        engine.currentTime = 1000
        player.seek(to: 200)
        XCTAssertEqual(engine.currentTime, 200)
        player.seek(to: 9999)
        XCTAssertEqual(engine.currentTime, 3600)
        player.seek(to: -5)
        XCTAssertEqual(engine.currentTime, 0)
    }

    func testSeekWithNothingLoadedDoesNothing() {
        engine.currentTime = 10
        player.seek(to: 100)
        XCTAssertEqual(engine.currentTime, 10)
    }

    func testTickSavesPositionAndMarksPlayedNearTheEnd() throws {
        try player.play(a)
        engine.currentTime = 1000
        player.tick()
        XCTAssertEqual(try library.episode(id: a.id)?.position, 1000)
        XCTAssertNil(try library.episode(id: a.id)?.playedAt)
        engine.currentTime = 3590
        player.tick()
        XCTAssertEqual(try library.episode(id: a.id)?.playedAt, now)
    }

    func testFinishingMarksPlayedAndStops() throws {
        try player.play(a)
        engine.currentTime = 3600
        player.didFinish()
        XCTAssertEqual(try library.episode(id: a.id)?.playedAt, now)
        XCTAssertEqual(try library.episode(id: a.id)?.position, 0)
        XCTAssertFalse(player.isPlaying)
    }

    /// Marked played in its last seconds but still loaded: play starts it over.
    func testPlayingAFinishedCurrentEpisodeStartsOver() throws {
        try player.play(a)
        engine.currentTime = 3590
        player.tick()
        player.pause()
        engine.loaded = nil
        try player.play(a)
        XCTAssertEqual(engine.loaded?.1, 0)
        XCTAssertTrue(player.isPlaying)
    }

    func testReplayingAPlayedEpisodeTracksProgressAgain() throws {
        try library.setPlayed(at: now, episodeID: a.id)
        try player.play(a)
        engine.currentTime = 2400
        player.pause()
        let stored = try XCTUnwrap(library.episode(id: a.id))
        XCTAssertNil(stored.playedAt)
        XCTAssertEqual(stored.position, 2400)
    }

    /// The mini-player shows while an episode is loaded: a finished one would
    /// stay up with nothing to clear it.
    func testAFinishedEpisodeLeavesThePlayer() throws {
        try player.play(a)
        engine.currentTime = 3600
        player.didFinish()
        XCTAssertNil(player.current)
        player.togglePlayPause()
        XCTAssertFalse(player.isPlaying)
    }

    func testMarkingTheCurrentEpisodePlayedStopsTickFromOverwritingIt() throws {
        try player.play(a)
        engine.currentTime = 1000
        try player.setPlayed(true, episodeID: a.id)
        player.tick()
        let stored = try XCTUnwrap(library.episode(id: a.id))
        XCTAssertEqual(stored.position, 0)
        XCTAssertEqual(stored.playedAt, now)
    }

    func testMarkingTheCurrentEpisodeUnplayedResumesTracking() throws {
        try player.play(a)
        try player.setPlayed(true, episodeID: a.id)
        try player.setPlayed(false, episodeID: a.id)
        engine.currentTime = 50
        player.tick()
        XCTAssertEqual(try library.episode(id: a.id)?.position, 50)
    }

    func testMarkingAnotherEpisodeLeavesTheCurrentOneAlone() throws {
        try player.play(a)
        try player.setPlayed(true, episodeID: b.id)
        XCTAssertFalse(player.current!.isPlayed)
        XCTAssertNotNil(try library.episode(id: b.id)?.playedAt)
    }

    func testUnloadSavesAndForgetsTheEpisode() throws {
        try player.play(a)
        engine.currentTime = 99
        player.unload()
        XCTAssertNil(player.current)
        XCTAssertFalse(player.isPlaying)
        XCTAssertNil(engine.playingRate)
        XCTAssertEqual(try library.episode(id: a.id)?.position, 99)
    }

    func testSpeedAppliesNowAndCarriesToTheNextEpisode() throws {
        try player.play(a)
        player.setSpeed(1.5)
        XCTAssertEqual(engine.playingRate, 1.5)
        try player.play(b)
        XCTAssertEqual(engine.playingRate, 1.5)
    }

    func testSpeedChangeWhilePausedDoesNotStartPlayback() throws {
        try player.play(a)
        player.pause()
        player.setSpeed(2)
        XCTAssertNil(engine.playingRate)
        player.togglePlayPause()
        XCTAssertEqual(engine.playingRate, 2)
    }

    func testSpeedIsRememberedAcrossLaunches() throws {
        player.setSpeed(1.5)
        let relaunched = Player(library: library, engine: FakeEngine())
        XCTAssertEqual(relaunched.speed, 1.5)
    }

    func testAStoredSpeedOffTheListStartsAtOne() throws {
        for stored in ["7", "-1", "fast", "0"] {
            try library.setSetting("speed", to: stored)
            XCTAssertEqual(Player(library: library, engine: FakeEngine()).speed, 1.0, stored)
        }
    }

    // MARK: a show's own speed

    func testStartingAnEpisodePlaysAtItsShowsSpeed() throws {
        player.setDefaultSpeed(1.2)
        try library.setSpeed(2, podcastID: a.podcastID)
        try player.play(a)
        XCTAssertEqual(player.speed, 2)
        XCTAssertEqual(engine.playingRate, 2)
    }

    func testAnEpisodeOfAShowWithoutItsOwnSpeedPlaysAtTheDefault() throws {
        let other = try otherShowsEpisode()
        try library.setSpeed(2, podcastID: a.podcastID)
        player.setDefaultSpeed(1.2)
        try player.play(a)
        try player.play(other)
        XCTAssertEqual(engine.playingRate, 1.2)
    }

    func testChangingTheDefaultSpeedLeavesAShowWithItsOwnSpeed() throws {
        try library.setSpeed(2, podcastID: a.podcastID)
        try player.play(a)
        player.setDefaultSpeed(1.5)
        XCTAssertEqual(engine.playingRate, 2, "playing now")
        try player.play(b)
        XCTAssertEqual(engine.playingRate, 2, "the show's next episode")
        XCTAssertEqual(try library.podcast(id: a.podcastID)?.speed, 2)
        XCTAssertEqual(player.defaultSpeed, 1.5)
    }

    func testChangingTheDefaultSpeedAppliesToAnEpisodeFollowingIt() throws {
        try player.play(a)
        player.setDefaultSpeed(1.5)
        XCTAssertEqual(engine.playingRate, 1.5)
    }

    /// The player's speed button speaks for whatever set the speed playing
    /// now: the show's own, or the default.
    func testThePlayersSpeedChangesTheShowsOwnSpeedNotTheDefault() throws {
        player.setDefaultSpeed(1.2)
        try library.setSpeed(2, podcastID: a.podcastID)
        try player.play(a)
        player.setSpeed(2.5)
        XCTAssertEqual(engine.playingRate, 2.5)
        XCTAssertEqual(try library.podcast(id: a.podcastID)?.speed, 2.5)
        XCTAssertEqual(player.defaultSpeed, 1.2)
        XCTAssertEqual(Player(library: library, engine: FakeEngine()).defaultSpeed, 1.2, "nor the remembered one")
    }

    func testThePlayersSpeedChangesTheDefaultForAShowWithoutItsOwn() throws {
        try player.play(a)
        player.setSpeed(1.8)
        XCTAssertEqual(player.defaultSpeed, 1.8)
        XCTAssertNil(try library.podcast(id: a.podcastID)?.speed)
    }

    func testGivingAShowASpeedAppliesToItsEpisodePlayingNow() throws {
        try player.play(a)
        try player.setSpeed(2, podcastID: a.podcastID)
        XCTAssertEqual(engine.playingRate, 2)
        try player.setSpeed(nil, podcastID: a.podcastID)
        XCTAssertEqual(engine.playingRate, 1.0, "back to the default")
        XCTAssertNil(try library.podcast(id: a.podcastID)?.speed)
    }

    func testGivingAnotherShowASpeedLeavesWhatIsPlaying() throws {
        let other = try otherShowsEpisode()
        try player.play(a)
        try player.setSpeed(2, podcastID: other.podcastID)
        XCTAssertEqual(engine.playingRate, 1.0)
        XCTAssertEqual(try library.podcast(id: other.podcastID)?.speed, 2)
    }

    func testARestoredEpisodeIsCuedAtItsShowsSpeed() throws {
        try player.play(a)
        player.pause()
        try library.setSpeed(2, podcastID: a.podcastID)
        let relaunched = Player(library: library, engine: FakeEngine())
        XCTAssertEqual(relaunched.speed, 1.0)
        try relaunched.restore()
        XCTAssertEqual(relaunched.speed, 2)
    }

    func testAShowSpeedOffTheListIsIgnored() throws {
        try library.setSpeed(7, podcastID: a.podcastID)
        try player.play(a)
        XCTAssertEqual(engine.playingRate, 1.0)
    }

    private func otherShowsEpisode() throws -> Episode {
        let id = try library.addPodcast(feedURL: URL(string: "https://x.test/other")!, title: nil)
        let ep = ParsedEpisode(guid: "o", title: "o", summary: nil, audioURL: URL(string: "https://x.test/o.mp3")!,
                               audioType: nil, audioLength: nil, duration: 3600, publishedAt: nil, artworkURL: nil, transcripts: [])
        try library.apply(ParsedFeed(title: "O", episodes: [ep]), to: id, validators: Validators(), at: now)
        return try library.episodes(podcastID: id)[0]
    }
}
