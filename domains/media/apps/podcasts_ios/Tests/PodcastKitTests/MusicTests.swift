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
