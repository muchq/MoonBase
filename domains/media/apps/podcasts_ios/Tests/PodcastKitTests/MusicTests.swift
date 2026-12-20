@testable import PodcastKit
import XCTest

final class MusicTests: XCTestCase {
    func testReturningFromSettingsAfterDenialRechecksAccessAndStartsObservingOnce() {
        var access = MusicAccess()
        XCTAssertFalse(access.opened)
        XCTAssertEqual(access.checked(authorized: false), .none)
        XCTAssertTrue(access.opened)
        XCTAssertEqual(access.checked(authorized: true), .begin)
        XCTAssertEqual(access.checked(authorized: true), .none)
        XCTAssertEqual(access.checked(authorized: false), .end)
        XCTAssertTrue(access.opened)
        XCTAssertEqual(access.checked(authorized: true), .begin)
    }

    func testAlbumsFollowDiscAndTrackWhilePlaylistsKeepTheirOrderAndDuplicates() {
        func track(_ id: UInt64, _ title: String, _ disc: Int, _ number: Int) -> Song {
            Song(id: id, url: URL(fileURLWithPath: "/song"), title: title, artist: "Björk", album: "Live",
                 albumID: 123, disc: disc, track: number, duration: 190)
        }
        let catalog = MusicCatalog(songs: [track(1, "A", 2, 1), track(2, "C", 1, 2), track(3, "B", 1, 1)],
                                   playlists: [(1, "Set", [2, 1, 99, 2]), (2, "Unavailable", [99])])
        XCTAssertEqual(catalog.songs.map(\.id), [1, 3, 2])
        XCTAssertEqual(catalog.albums.first?.songs.map(\.id), [3, 2, 1])
        XCTAssertEqual(catalog.artists.count, 1)
        XCTAssertEqual(catalog.playlists.count, 1)
        XCTAssertEqual(catalog.playlists.first?.songs.map(\.id), [2, 1, 2])
        XCTAssertTrue(catalog.songs[0].matches("bjork"))
        XCTAssertTrue(catalog.songs[0].matches("LIVE"))
        XCTAssertFalse(catalog.songs[0].matches("missing"))
    }

    func testQueueWholeCollectionsWithoutInterruptingTheCurrentSong() {
        var queue = MusicQueue()
        queue.start([1, 2, 3], at: 1)
        queue.enqueue(contentsOf: [4, 5, 6], next: true)
        queue.enqueue(contentsOf: [7, 8, 7], next: false)
        XCTAssertEqual(queue.current, 2)
        XCTAssertEqual(Array(queue.upcoming), [4, 5, 6, 3, 7, 8, 7])
    }

    func testRepeatOneOnlyRepeatsOnNaturalFinish() {
        var q = MusicQueue()
        q.start([1, 2], at: 0)
        q.repeatMode = .one
        XCTAssertTrue(q.advance(automatic: true))
        XCTAssertEqual(q.current, 1)
        XCTAssertTrue(q.advance(automatic: false))
        XCTAssertEqual(q.current, 2)
        q.repeatMode = .off
        XCTAssertFalse(q.advance(automatic: true))
        q.repeatMode = .all
        XCTAssertTrue(q.advance(automatic: true))
        XCTAssertEqual(q.current, 1)
    }

    func testPlayNextAndLastAndRemoveOnlyUpcoming() {
        var q = MusicQueue()
        q.start([1, 2, 3], at: 1)
        q.enqueue(4, next: true)
        q.enqueue(5, next: false)
        q.remove(at: 1)
        q.remove(at: 3)
        XCTAssertEqual(q.ids, [1, 2, 4, 5])
        XCTAssertEqual(Array(q.upcoming), [4, 5])
    }

    func testLibraryChangesKeepTheRightOccurrenceOrStop() {
        var q = MusicQueue()
        q.start([1, 2, 3, 2, 4, 5], at: 3)
        q.retainAvailable([2, 4])
        XCTAssertEqual(q.index, 1)
        XCTAssertEqual(q.current, 2)
        XCTAssertEqual(Array(q.upcoming), [4])
        q.retainAvailable([4])
        XCTAssertNil(q.current)
        XCTAssertFalse(q.advance(automatic: true))
    }
}

extension MusicTests {
    private var track: Song {
        Song(id: UInt64.max, url: URL(string: "ipod-library://item/item.mp3?id=42")!,
             title: "Home", artist: "Mira", album: "Road", albumID: 7, disc: 1, track: 3, duration: 180)
    }

    func testCachedIndexRequiresMatchingLibraryDateAndKeepsPlaylistDuplicates() throws {
        let url = URL.temporaryDirectory.appending(path: UUID().uuidString)
        defer { try? FileManager.default.removeItem(at: url) }
        let date = Date()
        let source = MusicCatalog(songs: [track], playlists: [(42, "Test", [track.id, track.id])])
        try source.saveIndex(to: url, modified: date)
        let cached = try XCTUnwrap(MusicCatalog(indexAt: url, modified: date))
        XCTAssertEqual(cached.songs, [track])
        XCTAssertEqual(cached.artists.first?.songs, [track])
        XCTAssertEqual(cached.albums.first?.songs, [track])
        XCTAssertEqual(cached.playlists.first?.songs, [track, track])
        XCTAssertEqual(cached.byID[track.id], track)
        XCTAssertNil(MusicCatalog(indexAt: url, modified: date.addingTimeInterval(1)))
        try Data("bad index".utf8).write(to: url)
        XCTAssertNil(MusicCatalog(indexAt: url, modified: date))
    }

    func testClearDuringCatalogLoadTrimsBothRestoreSnapshotAndDisk() throws {
        let db = try Database(path: ":memory:")
        let library = try Library(database: db)
        var saved = MusicQueue()
        saved.start([7, track.id, track.id, 9], at: 1)
        saved.repeatMode = .all
        library.saveMusicQueue(saved)
        library.saveMusicPosition(23.5, songID: track.id)
        var pending = library.savedMusicQueue()
        var live = MusicQueue()

        library.clearUpcomingMusic(in: &live, restoring: &pending)

        XCTAssertNil(live.current)
        let trimmed = try XCTUnwrap(pending)
        XCTAssertEqual(trimmed.ids, [7, track.id])
        XCTAssertEqual(trimmed.current, track.id)
        XCTAssertEqual(trimmed.repeatMode, .all)
        let reopened = try Library(database: db)
        XCTAssertEqual(reopened.savedMusicQueue(), trimmed)
        XCTAssertEqual(reopened.musicPosition(for: track), 23.5)
    }

    func testClearLiveAlbumKeepsHistoryCurrentRepeatAndPosition() throws {
        let library = try Library(database: Database(path: ":memory:"))
        var live = MusicQueue()
        live.start([7, track.id, 9], at: 1)
        live.repeatMode = .one
        library.saveMusicPosition(23.5, songID: track.id)
        var pending: MusicQueue?

        library.clearUpcomingMusic(in: &live, restoring: &pending)

        XCTAssertNil(pending)
        XCTAssertEqual(live.ids, [7, track.id])
        XCTAssertEqual(live.current, track.id)
        XCTAssertEqual(live.repeatMode, .one)
        XCTAssertEqual(library.musicPosition(for: track), 23.5)
    }

    func testReopenMusicKeepsQueuePositionAndRepeatAndStopClearsThem() throws {
        let db = try Database(path: ":memory:")
        let library = try Library(database: db)
        var q = MusicQueue()
        q.start([7, track.id, 9, track.id], at: 1)
        q.repeatMode = .all
        library.saveMusicQueue(q)
        library.saveMusicPosition(13, songID: 7)
        XCTAssertEqual(library.musicPosition(for: track), 0)
        library.saveMusicPosition(23.5, songID: track.id)
        let reopened = try Library(database: db)
        XCTAssertEqual(reopened.savedMusicQueue(), q)
        XCTAssertEqual(reopened.musicPosition(for: track), 23.5)
        reopened.saveMusicQueue(MusicQueue())
        XCTAssertNil(reopened.savedMusicQueue())
        XCTAssertEqual(reopened.musicPosition(for: track), 0)
    }

    func testMusicSectionOrder() {
        XCTAssertEqual(MusicSection.allCases, [.albums, .artists, .songs, .playlists])
    }

    func testReopenLastVisibleTabOnly() throws {
        let library = try Library(database: Database(path: ":memory:"))
        XCTAssertEqual(library.lastTab(), .podcasts)
        try library.setTab(.music, shown: true)
        library.selectTab(.music)
        XCTAssertEqual(library.lastTab(), .music)
        try library.setTab(.music, shown: false)
        XCTAssertEqual(library.lastTab(), .podcasts)
    }
}
