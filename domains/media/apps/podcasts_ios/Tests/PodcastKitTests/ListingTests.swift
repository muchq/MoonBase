import XCTest
@testable import PodcastKit

/// A refresh rewrites every podcast's validators and refresh time; the
/// library shows neither, so it isn't redrawn for them (a redraw rebuilds a
/// long-press menu under the finger).
final class ListingTests: XCTestCase {
    private func podcast(_ id: Int64, _ title: String, folderID: Int64? = nil) -> Podcast {
        Podcast(id: id, feedURL: URL(string: "https://x.test/\(id)")!, title: title, author: nil, summary: nil,
                artworkURL: nil, validators: Validators(), lastRefreshedAt: nil, autoDownload: false, folderID: folderID)
    }

    private lazy var before = [podcast(1, "Radiolab"), podcast(2, "Cerebro", folderID: 7)]

    func testARefreshAloneChangesNothingListed() {
        var after = before
        for i in after.indices {
            after[i].validators = Validators(etag: "\"v\(i)\"", lastModified: "Mon, 14 Dec 2026 23:21:00 GMT")
            after[i].lastRefreshedAt = Date()
        }
        XCTAssertTrue(Podcast.listsTheSame(before, after))
    }

    func testWhatTheLibraryShowsIsAChange() {
        var renamed = before
        renamed[0].title = "Radiolab Presents"
        var filed = before
        filed[0].folderID = 7
        var art = before
        art[1].artworkURL = URL(string: "https://x.test/2.png")
        XCTAssertFalse(Podcast.listsTheSame(before, renamed))
        XCTAssertFalse(Podcast.listsTheSame(before, filed))
        XCTAssertFalse(Podcast.listsTheSame(before, art))
        XCTAssertFalse(Podcast.listsTheSame(before, before.reversed()))
        XCTAssertFalse(Podcast.listsTheSame(before, Array(before.dropLast())))
    }
}
