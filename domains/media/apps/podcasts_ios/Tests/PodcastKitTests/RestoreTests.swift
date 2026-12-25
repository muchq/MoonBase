import XCTest
@testable import PodcastKit

/// Quitting mid-episode and reopening shows it again, paused where it was.
final class RestoreTests: XCTestCase {
    private var library: Library!
    private var podcastID: Int64!
    private var a: Episode!
    private var b: Episode!

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
        podcastID = try library.addPodcast(feedURL: URL(string: "https://x.test/f")!, title: nil)
        let eps = ["a", "b"].map {
            ParsedEpisode(guid: $0, title: $0, summary: nil, audioURL: URL(string: "https://x.test/\($0).mp3")!,
                          audioType: nil, audioLength: nil, duration: 3600, publishedAt: nil, artworkURL: nil, transcripts: [])
        }
        try library.apply(ParsedFeed(title: "S", episodes: eps), to: podcastID, validators: Validators(), at: .now)
        let stored = try library.episodes(podcastID: podcastID)
        a = stored.first { $0.guid == "a" }
        b = stored.first { $0.guid == "b" }
    }

    /// A fresh player on the same library, as after a relaunch.
    private func relaunch() throws -> (Player, FakeEngine) {
        let engine = FakeEngine()
        let player = Player(library: library, engine: engine)
        try player.restore()
        return (player, engine)
    }

    func testRelaunchShowsTheEpisodePausedWhereItWas() throws {
        let engine = FakeEngine()
        let player = Player(library: library, engine: engine)
        try player.play(a)
        engine.currentTime = 600
        player.pause()

        let (restored, restoredEngine) = try relaunch()
        XCTAssertEqual(restored.current?.id, a.id)
        XCTAssertFalse(restored.isPlaying)
        XCTAssertEqual(restoredEngine.loaded?.0, a.audioURL)
        XCTAssertEqual(restoredEngine.loaded?.1, 600)
        XCTAssertNil(restoredEngine.playingRate, "loaded, not playing")
    }

    func testTheLastEpisodePlayedIsTheOneRestored() throws {
        let player = Player(library: library, engine: FakeEngine())
        try player.play(a)
        try player.play(b)
        XCTAssertEqual(try relaunch().0.current?.id, b.id)
    }

    func testNothingIsRestoredBeforeAnythingPlays() throws {
        XCTAssertNil(try relaunch().0.current)
    }

    func testAnUnloadedEpisodeIsNotRestored() throws {
        let player = Player(library: library, engine: FakeEngine())
        try player.play(a)
        player.unload()
        XCTAssertNil(try relaunch().0.current)
    }

    func testAFinishedEpisodeIsNotRestored() throws {
        let player = Player(library: library, engine: FakeEngine())
        try player.play(a)
        player.didFinish()
        XCTAssertNil(try relaunch().0.current)
    }

    func testAnEpisodeWhosePodcastIsGoneIsNotRestored() throws {
        let player = Player(library: library, engine: FakeEngine())
        try player.play(a)
        _ = try library.remove(podcastID: podcastID)
        let (restored, engine) = try relaunch()
        XCTAssertNil(restored.current)
        XCTAssertNil(engine.loaded)
    }

    func testSettingsAreKeptAndCleared() throws {
        XCTAssertNil(try library.setting(.speed))
        try library.setSetting(.speed, to: "v")
        try library.setSetting(.speed, to: "w")
        XCTAssertEqual(try library.setting(.speed), "w")
        try library.setSetting(.speed, to: nil)
        XCTAssertNil(try library.setting(.speed))
    }
}
