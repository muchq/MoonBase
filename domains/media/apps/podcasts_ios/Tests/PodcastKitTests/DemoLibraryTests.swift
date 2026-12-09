import XCTest
@testable import PodcastKit

/// The UI tests' screenshots show this library, offline.
final class DemoLibraryTests: XCTestCase {
    func testSeedFillsFoldersAndLeavesSomeUnfiled() throws {
        let library = try Library(database: Database(path: ":memory:"))
        try DemoLibrary.seed(library, now: Date(timeIntervalSince1970: 1_800_000_000))
        let shelf = Shelf(folders: try library.folders(), podcasts: try library.podcasts())
        XCTAssertGreaterThanOrEqual(shelf.folders.count, 2)
        XCTAssertTrue(shelf.folders.allSatisfy { !$0.podcasts.isEmpty })
        XCTAssertFalse(shelf.unfiled.isEmpty, "the Add Podcasts sheet needs candidates")
        XCTAssertFalse(try library.searchTranscripts("telescope").isEmpty, "transcript search has something to find")
        for podcast in try library.podcasts() {
            XCTAssertFalse(try library.episodes(podcastID: podcast.id).isEmpty, podcast.title)
        }
    }
}
