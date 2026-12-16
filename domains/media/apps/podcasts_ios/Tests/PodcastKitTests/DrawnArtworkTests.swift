import Foundation
import PodcastKit
import XCTest

final class DrawnArtworkTests: XCTestCase {
    private let art = URL(string: "https://cdn.example/art.jpg")!
    private final class Cover {}

    @MainActor func testADrawnSizeIsExact() async {
        let drawn = DrawnArtwork<Cover>()
        let tile = Cover()
        drawn.keep(tile, art, side: 130, cost: 1)

        let hit = drawn.image(art, side: 130)
        XCTAssertTrue(hit?.image === tile)
        XCTAssertEqual(hit?.exact, true)
    }

    /// A podcast page opened from the grid starts with the grid's cover.
    @MainActor func testASizeNotDrawnYetStartsWithAnotherSizeOfTheSameCover() async {
        let drawn = DrawnArtwork<Cover>()
        let tile = Cover()
        drawn.keep(tile, art, side: 130, cost: 1)

        let header = drawn.image(art, side: 180)
        XCTAssertTrue(header?.image === tile)
        XCTAssertEqual(header?.exact, false)
    }

    @MainActor func testTheStandInIsTheLargestDrawn() async {
        let drawn = DrawnArtwork<Cover>()
        let tile = Cover()
        drawn.keep(tile, art, side: 130, cost: 1)
        drawn.keep(Cover(), art, side: 44, cost: 1)

        XCTAssertTrue(drawn.image(art, side: 180)?.image === tile)
    }

    @MainActor func testAnotherCoverIsNoStandIn() async {
        let drawn = DrawnArtwork<Cover>()
        drawn.keep(Cover(), art, side: 130, cost: 1)

        XCTAssertNil(drawn.image(URL(string: "https://cdn.example/other.jpg")!, side: 130))
    }
}
