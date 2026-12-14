import XCTest
@testable import PodcastKit

/// A player over three episodes, a, b and c, with a clock the test moves.
class PlayerFixture: XCTestCase {
    var library: Library!
    var engine: FakeEngine!
    var player: Player!
    var a: Episode!
    var b: Episode!
    var c: Episode!
    var now = Date(timeIntervalSince1970: 1_800_000_000)

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
        let id = try library.addPodcast(feedURL: URL(string: "https://x.test/f")!, title: nil)
        let eps = ["a", "b", "c"].map {
            ParsedEpisode(guid: $0, title: $0, summary: nil, audioURL: URL(string: "https://x.test/\($0).mp3")!,
                          audioType: nil, audioLength: nil, duration: 3600, publishedAt: nil, artworkURL: nil, transcripts: [])
        }
        try library.apply(ParsedFeed(title: "S", episodes: eps), to: id, validators: Validators(), at: now)
        let stored = try library.episodes(podcastID: id)
        a = stored.first { $0.guid == "a" }
        b = stored.first { $0.guid == "b" }
        c = stored.first { $0.guid == "c" }
        engine = FakeEngine()
        player = makePlayer()
    }

    /// Another launch over the same library.
    func makePlayer() -> Player {
        Player(library: library, engine: engine, now: { [unowned self] in now })
    }

    func upNextTitles() throws -> [String] {
        try player.upNextEpisodes().map(\.title)
    }
}

final class UpNextTests: PlayerFixture {
    func testPlayNextGoesFirstAndPlayLastGoesLast() throws {
        try player.play(a)
        player.playLast(b)
        player.playNext(c)
        XCTAssertEqual(try upNextTitles(), ["c", "b"])
    }

    func testQueueingAnEpisodeAgainMovesIt() throws {
        player.playLast(a)
        player.playLast(b)
        player.playLast(a)
        XCTAssertEqual(try upNextTitles(), ["b", "a"])
        player.playNext(a)
        XCTAssertEqual(try upNextTitles(), ["a", "b"])
    }

    func testTheCurrentEpisodeIsNotQueuedBehindItself() throws {
        try player.play(a)
        player.playNext(a)
        XCTAssertEqual(try upNextTitles(), [])
    }

    func testPlayingAQueuedEpisodeTakesItOffTheQueue() throws {
        player.playLast(a)
        player.playLast(b)
        try player.play(b)
        XCTAssertEqual(try upNextTitles(), ["a"])
    }

    func testFinishingPlaysTheNextEpisodeFromWhereItWasLeft() throws {
        try library.savePosition(300, episodeID: b.id)
        try player.play(a)
        player.playLast(b)
        player.playLast(c)
        player.didFinish()
        XCTAssertEqual(player.current?.id, b.id)
        XCTAssertTrue(player.isPlaying)
        XCTAssertEqual(engine.loaded?.0, b.audioURL)
        XCTAssertEqual(engine.loaded?.1, 300)
        XCTAssertEqual(try upNextTitles(), ["c"])
        XCTAssertTrue(try library.episode(id: a.id)!.isPlayed, "the finished one is still marked played")
    }

    func testFinishingWithNothingQueuedStops() throws {
        try player.play(a)
        player.didFinish()
        XCTAssertEqual(player.current?.id, a.id)
        XCTAssertFalse(player.isPlaying)
    }

    /// Marked played while it waited: playing it would start it over.
    func testFinishingSkipsQueuedEpisodesAlreadyPlayed() throws {
        try player.play(a)
        player.playLast(b)
        player.playLast(c)
        try player.setPlayed(true, episodeID: b.id)
        player.didFinish()
        XCTAssertEqual(player.current?.id, c.id)
        XCTAssertEqual(try upNextTitles(), [])
    }

    func testRemovingAndReordering() throws {
        player.playLast(a)
        player.playLast(b)
        player.playLast(c)
        player.moveUpNext(from: IndexSet(integer: 2), to: 0)
        XCTAssertEqual(try upNextTitles(), ["c", "a", "b"])
        player.moveUpNext(from: IndexSet(integer: 0), to: 2)
        XCTAssertEqual(try upNextTitles(), ["a", "c", "b"], "SwiftUI counts the destination before the move")
        player.removeFromUpNext(a.id)
        XCTAssertEqual(try upNextTitles(), ["c", "b"])
    }

    func testTheQueueIsKeptAcrossLaunches() throws {
        player.playLast(b)
        player.playLast(a)
        player = makePlayer()
        XCTAssertEqual(try upNextTitles(), ["b", "a"])
    }

    /// Its podcast was removed.
    func testAQueuedEpisodeThatHasGoneIsSkipped() throws {
        player.playLast(a)
        player.playLast(b)
        _ = try library.remove(podcastID: a.podcastID)
        XCTAssertEqual(try upNextTitles(), [])
    }
}
