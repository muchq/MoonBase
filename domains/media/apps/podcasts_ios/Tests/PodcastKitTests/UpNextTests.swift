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
    /// On disk, so a test can open a second connection to break it.
    let path = NSTemporaryDirectory() + "player-\(UUID().uuidString).sqlite"

    override func setUpWithError() throws {
        library = try Library(database: Database(path: path))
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

    override func tearDown() {
        try? FileManager.default.removeItem(atPath: path)
    }

    /// One episode in a podcast of its own.
    func addPodcast(episode title: String) throws -> Episode {
        let id = try library.addPodcast(feedURL: URL(string: "https://x.test/\(title)")!, title: nil)
        let episode = ParsedEpisode(guid: title, title: title, summary: nil, audioURL: URL(string: "https://x.test/\(title).mp3")!,
                                    audioType: nil, audioLength: nil, duration: 3600, publishedAt: nil, artworkURL: nil, transcripts: [])
        try library.apply(ParsedFeed(title: title, episodes: [episode]), to: id, validators: Validators(), at: now)
        return try library.episodes(podcastID: id)[0]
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
    func testClearUpNextPersistsWithoutStoppingPlaybackOrEditingPlaylist() throws {
        try player.play(a)
        let mix = try XCTUnwrap(TimedMix(SoundMix([.pink: 0.5]), duration: 120))
        let list = MixedPlaylist(name: "Evening", items: [.episode(b.id), .song(7), .sound(mix)])
        try library.savePlaylist(list)
        player.loadPlaylist(list)
        player.playLast(c)
        XCTAssertEqual(makePlayer().pending.count, 4)

        player.clearUpNext()
        XCTAssertTrue(player.pending.isEmpty)
        XCTAssertEqual(player.current?.id, a.id)
        XCTAssertTrue(player.isPlaying)
        XCTAssertTrue(makePlayer().pending.isEmpty)
        XCTAssertEqual(try library.mixedPlaylists(), [list])
    }

    func testClearAlbumTailPreservesHistoryCurrentAndRepeatAfterReopening() throws {
        var queue = MusicQueue()
        queue.start([1, 2, 2, 3], at: 1)
        queue.repeatMode = .all
        library.saveMusicQueue(queue)
        queue.keepThroughCurrent()
        library.saveMusicQueue(queue)
        let restored = try XCTUnwrap(library.savedMusicQueue())
        XCTAssertEqual(restored.ids, [1, 2])
        XCTAssertEqual(restored.current, 2)
        XCTAssertTrue(restored.upcoming.isEmpty)
        XCTAssertEqual(restored.repeatMode, .all)
    }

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
        player.playLast(a)
        XCTAssertEqual(try upNextTitles(), [])
    }

    func testPlayingAQueuedEpisodeTakesItOffTheQueue() throws {
        player.playLast(a)
        player.playLast(b)
        try player.play(b)
        XCTAssertEqual(try upNextTitles(), ["a"])
        player = makePlayer()
        XCTAssertEqual(try upNextTitles(), ["a"], "and stays off it")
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
        XCTAssertNil(player.current)
        XCTAssertFalse(player.isPlaying)
    }

    func testFinishingKeepsTheNextQueuedWhenItCannotBeLoaded() throws {
        try player.play(a)
        player.playLast(b)
        try Database(path: path).execute("""
            CREATE TRIGGER no_now_playing BEFORE UPDATE ON setting WHEN NEW.key = 'now_playing'
            BEGIN SELECT RAISE(ABORT, 'disk full'); END
            """)
        player.didFinish()
        XCTAssertEqual(try upNextTitles(), ["b"])
        XCTAssertEqual(try makePlayer().upNextEpisodes().map(\.title), ["b"], "still queued after a relaunch")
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
        player = makePlayer()
        XCTAssertEqual(try upNextTitles(), ["c", "b"], "kept across launches")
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

    /// The list's rows are what `onMove` counts.
    func testReorderingAfterAQueuedEpisodeHasGone() throws {
        let gone = try addPodcast(episode: "gone")
        player.playLast(gone)
        player.playLast(a)
        player.playLast(b)
        _ = try library.remove(podcastID: gone.podcastID)
        XCTAssertEqual(try upNextTitles(), ["a", "b"])
        player.moveUpNext(from: IndexSet(integer: 1), to: 0)
        XCTAssertEqual(try upNextTitles(), ["b", "a"])
    }

    /// Episode ids are reused, so a removed podcast's would come back as
    /// another podcast's episodes.
    func testRemovingAPodcastTakesItsEpisodesOffTheQueue() throws {
        let gone = try addPodcast(episode: "gone")
        player.playLast(gone)
        player.playLast(a)
        try player.play(gone)
        try player.forgetPodcast(gone.podcastID)
        _ = try library.remove(podcastID: gone.podcastID)
        XCTAssertNil(player.current, "nor is it playing")
        let newcomer = try addPodcast(episode: "newcomer")
        XCTAssertEqual(newcomer.id, gone.id, "the premise: SQLite reuses the id")
        XCTAssertEqual(try upNextTitles(), ["a"])
    }

    /// Play after the end moves on rather than starting the finished one over.
    func testPlayingAfterSleepingAtTheEndPlaysWhatIsNext() throws {
        try player.play(a)
        player.playLast(b)
        player.sleepAtEndOfEpisode()
        player.didFinish()
        player.togglePlayPause()
        XCTAssertEqual(player.current?.id, b.id)
        XCTAssertTrue(player.isPlaying)
        XCTAssertTrue(try library.episode(id: a.id)!.isPlayed)
    }
}

final class SharedUpNextTests: PlayerFixture {
    private struct Catalog: SongLookup {
        func song(id: UInt64) -> Song? {
            guard id == 7 else { return nil }
            return Song(id: id, url: URL(fileURLWithPath: "/song"), title: "Song", artist: "Artist",
                        album: "Album", albumID: 1, disc: 1, track: 1, duration: 90)
        }
    }

    func testEpisodeHandsOffToSongThenFindsNextUnplayedEpisode() throws {
        try player.play(a)
        player.playLast(b)
        player.enqueueSongs([99, 7], next: true)
        player.playLast(c)
        try player.setPlayed(true, episodeID: b.id)
        XCTAssertEqual(player.didFinish(music: Catalog())?.id, 7)
        XCTAssertNil(player.current)
        XCTAssertFalse(player.isPlaying)
        XCTAssertTrue(try XCTUnwrap(library.episode(id: a.id)).isPlayed)
        XCTAssertEqual(player.nextQueued(music: Catalog()), .episode(c.id))
        XCTAssertEqual(makePlayer().pending, [.episode(c.id)])
    }

    func testOldQueueKeepsOrderThroughAlbumInsertionMoveAndDeletion() throws {
        try library.setSetting("up_next", to: "\(a.id),\(b.id)")
        player = makePlayer()
        player.enqueueSongs([7, 8, 7], next: true)
        player.enqueueSongs([UInt64.max], next: false)
        XCTAssertEqual(player.upNext, [a.id, b.id])
        player.moveUpNext(from: [3], to: 1)
        player.removeQueued(at: [0])
        XCTAssertEqual(makePlayer().pending, [.episode(a.id), .song(8), .song(7), .episode(b.id), .song(.max)])
    }

    func testTimedSleepCarriesAcrossMusicAndBlocksAnExpiredHandoff() throws {
        try player.play(a)
        player.setSleepTimer(minutes: 5)
        player.enqueueSongs([7], next: false)
        XCTAssertEqual(player.didFinish(music: Catalog())?.id, 7)
        XCTAssertEqual(player.sleepRemaining, 300)
        try player.play(b)
        player.enqueueSongs([7], next: false)
        now += 300
        XCTAssertNil(player.didFinish(music: Catalog()))
        XCTAssertEqual(player.pending, [.song(7)])
    }

    func testSleepAtEndKeepsSongForLater() throws {
        try player.play(a)
        player.enqueueSongs([7], next: false)
        player.sleepAtEndOfEpisode()
        XCTAssertNil(player.didFinish(music: Catalog()))
        XCTAssertNil(player.sleepTimer)
        XCTAssertEqual(makePlayer().pending, [.song(7)])
    }

    func testUnavailableCatalogKeepsSongsAcrossRelaunchUntilAccessReturns() throws {
        try player.play(a)
        player.enqueueSongs([7, 7], next: false)
        player.playLast(b)
        XCTAssertNil(player.didFinish(music: nil))
        player = makePlayer()
        XCTAssertNil(player.nextQueued(music: nil))
        XCTAssertEqual(player.pending, [.song(7), .song(7), .episode(b.id)])
        XCTAssertEqual(makePlayer().nextQueued(music: Catalog()), .song(7))
    }

    func testLibraryStillLoadingPreservesSongsAndMissingSongsAreSkippedAfterScan() throws {
        try player.play(a)
        player.enqueueSongs([9], next: false)
        player.playLast(b)
        XCTAssertNil(player.didFinish())
        XCTAssertEqual(player.pending, [.song(9), .episode(b.id)])
        XCTAssertEqual(player.nextQueued(music: Catalog()), .episode(b.id))
    }

    func testForgettingPodcastDoesNotRemoveSongWithSameID() throws {
        player.playLast(a)
        player.enqueueSongs([UInt64(a.id)], next: false)
        try player.forgetPodcast(a.podcastID)
        XCTAssertEqual(makePlayer().pending, [.song(UInt64(a.id))])
    }

    func testSharingAnAlbumKeepsMusicHistoryAndCurrentTrack() {
        var queue = MusicQueue()
        queue.start([1, 2, 3, 4], at: 1)
        player.enqueueSongs(Array(queue.upcoming), next: true)
        queue.keepThroughCurrent()
        player.playNext(a)
        XCTAssertEqual(queue.ids, [1, 2])
        XCTAssertEqual(queue.current, 2)
        XCTAssertEqual(player.pending, [.episode(a.id), .song(3), .song(4)])
    }
}
