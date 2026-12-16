import Foundation
import PodcastKit
import XCTest

final class DrawnArtworkTests: XCTestCase {
    private let art = URL(string: "https://cdn.example/art.jpg")!
    private final class Cover {}

    @MainActor func testADrawnSizeIsEnough() async {
        let drawn = DrawnArtwork<Cover>()
        let tile = Cover()
        drawn.keep(tile, art, side: 130, cost: 1)

        let hit = drawn.image(art, side: 130)
        XCTAssertTrue(hit?.image === tile)
        XCTAssertEqual(hit?.enough, true)
    }

    /// Drawn smaller, a larger cover looks the same: no load.
    @MainActor func testASmallerSizeUsesALargerCoverAsIs() async {
        let drawn = DrawnArtwork<Cover>()
        let header = Cover()
        drawn.keep(header, art, side: 180, cost: 1)

        let tile = drawn.image(art, side: 130)
        XCTAssertTrue(tile?.image === header)
        XCTAssertEqual(tile?.enough, true)
    }

    /// A podcast page opened from the grid starts with the grid's cover.
    @MainActor func testALargerSizeStartsWithASmallerCoverWhileItsOwnLoads() async {
        let drawn = DrawnArtwork<Cover>()
        let tile = Cover()
        drawn.keep(tile, art, side: 130, cost: 1)

        let header = drawn.image(art, side: 180)
        XCTAssertTrue(header?.image === tile)
        XCTAssertEqual(header?.enough, false)
    }

    /// Stretched past twice its size a cover is a smear; the placeholder is better.
    @MainActor func testATinyCoverIsNoStandInForAMuchLargerOne() async {
        let drawn = DrawnArtwork<Cover>()
        drawn.keep(Cover(), art, side: 44, cost: 1)

        XCTAssertNil(drawn.image(art, side: 280))
        XCTAssertNotNil(drawn.image(art, side: 88))
        XCTAssertNil(drawn.image(art, side: 89))
    }

    @MainActor func testTheLargestDrawnIsKept() async {
        let drawn = DrawnArtwork<Cover>()
        let tile = Cover()
        drawn.keep(tile, art, side: 130, cost: 1)
        drawn.keep(Cover(), art, side: 44, cost: 1)

        XCTAssertTrue(drawn.image(art, side: 180)?.image === tile)
    }

    /// A cover drawn again, as after a feed swaps its art, replaces the old.
    @MainActor func testTheSameSizeDrawnAgainReplacesIt() async {
        let drawn = DrawnArtwork<Cover>()
        drawn.keep(Cover(), art, side: 130, cost: 1)
        let again = Cover()
        drawn.keep(again, art, side: 130, cost: 1)

        XCTAssertTrue(drawn.image(art, side: 130)?.image === again)
    }

    @MainActor func testAnotherCoverIsNoStandIn() async {
        let drawn = DrawnArtwork<Cover>()
        drawn.keep(Cover(), art, side: 130, cost: 1)

        XCTAssertNil(drawn.image(URL(string: "https://cdn.example/other.jpg")!, side: 130))
    }
}
