import PodcastKit
import XCTest

final class MusicLibraryCountsTests: XCTestCase {
    func testEmptyLibrary() {
        let counts = MusicLibraryCounts()
        XCTAssertEqual(counts.total, 0)
        XCTAssertEqual(counts.withURL, 0)
    }

    func testOnlyMissingURLsAreOutsideTheURLBreakdown() {
        var counts = MusicLibraryCounts()
        counts.record(.missingURL)
        counts.record(.missingURL)
        XCTAssertEqual(counts.withURL, 0)
        counts.record(.protectedAsset)
        counts.record(.unplayable)
        counts.record(.unknown)
        XCTAssertEqual(counts.playable, 0)
        counts.record(.playable)
        XCTAssertEqual(counts.total, 6)
        XCTAssertEqual(counts.withURL, 4)
        XCTAssertEqual(counts.missingURL, 2)
        XCTAssertEqual(counts.playable, 1)
        XCTAssertEqual(counts.protectedAsset, 1)
        XCTAssertEqual(counts.unplayable, 1)
        XCTAssertEqual(counts.unknown, 1)
    }
}
