import XCTest
@testable import PodcastKit

/// A tile held over others in the grid: one move per tile passed.
final class GridDragTests: XCTestCase {
    func testHeldOverATileTakesItsPlaceOnce() {
        var drag = GridDrag()
        drag.begin("a")
        XCTAssertEqual(drag.over("b").map { [$0.id, $0.target] }, ["a", "b"])
        XCTAssertNil(drag.over("b"), "a held finger reports many times")
    }

    func testOverItselfMovesNothing() {
        var drag = GridDrag()
        drag.begin("a")
        XCTAssertNil(drag.over("a"))
    }

    /// Once the dragged tile takes a place it's under the finger; back over
    /// the tile it passed, that one moves again.
    func testBackOverATilePassedMovesAgain() {
        var drag = GridDrag()
        drag.begin("a")
        _ = drag.over("b")
        XCTAssertNil(drag.over("a"))
        XCTAssertEqual(drag.over("b").map { [$0.id, $0.target] }, ["a", "b"])
    }

    func testAGapBetweenTilesForgetsNothing() {
        var drag = GridDrag()
        drag.begin("a")
        _ = drag.over("b")
        XCTAssertNil(drag.over(nil))
        XCTAssertNil(drag.over("b"))
    }

    func testNoDragNoMoves() {
        var drag = GridDrag()
        XCTAssertNil(drag.over("b"))
        drag.begin("a")
        drag.end()
        XCTAssertNil(drag.over("b"))
        XCTAssertNil(drag.dragging)
    }
}

/// Where VoiceOver can move a tile: past a neighbour of its own kind only,
/// since folders always come first.
final class ShelfNeighboursTests: XCTestCase {
    /// Folders A, B, then podcasts x, y, by name.
    private var rows: [Shelf.Row] = []
    private var ids: [String: String] = [:]

    override func setUpWithError() throws {
        let library = try Library(database: Database(path: ":memory:"))
        for name in ["A", "B"] { try library.createFolder(named: name) }
        for name in ["x", "y"] { try library.addPodcast(feedURL: URL(string: "https://x.test/\(name)")!, title: name) }
        rows = Shelf(folders: try library.folders(), podcasts: try library.podcasts()).rows
        for row in rows {
            switch row {
            case .folder(let entry): ids[entry.folder.name] = row.id
            case .podcast(let podcast): ids[podcast.title] = row.id
            }
        }
    }

    private func neighbours(_ name: String) -> [String?] {
        let found = rows.neighbours(of: ids[name] ?? name)
        let names = Dictionary(uniqueKeysWithValues: ids.map { ($1, $0) })
        return [found.earlier.flatMap { names[$0] }, found.later.flatMap { names[$0] }]
    }

    func testAFolderMovesAmongFolders() {
        XCTAssertEqual(neighbours("A"), [nil, "B"])
    }

    func testTheLastFolderCannotMoveAmongPodcasts() {
        XCTAssertEqual(neighbours("B"), ["A", nil])
    }

    func testTheFirstPodcastCannotMoveAmongFolders() {
        XCTAssertEqual(neighbours("x"), [nil, "y"])
        XCTAssertEqual(neighbours("y"), ["x", nil])
    }

    func testAGoneRowHasNoNeighbours() {
        XCTAssertEqual(neighbours("podcast-999"), [nil, nil])
    }
}

/// Held near the top or bottom of the visible grid, it scrolls; faster nearer the edge.
final class EdgeScrollTests: XCTestCase {
    func testTheMiddleDoesNotScroll() {
        XCTAssertEqual(EdgeScroll.step(y: 400, top: 0, bottom: 800), 0)
    }

    func testAtTheTopEdgeItScrollsUpFastest() {
        XCTAssertEqual(EdgeScroll.step(y: 0, top: 0, bottom: 800), -EdgeScroll.fastest)
    }

    func testAtTheBottomEdgeItScrollsDownFastest() {
        XCTAssertEqual(EdgeScroll.step(y: 800, top: 0, bottom: 800), EdgeScroll.fastest)
    }

    func testHalfwayIntoTheBandItScrollsHalfSpeed() {
        XCTAssertEqual(EdgeScroll.step(y: 100 + EdgeScroll.band / 2, top: 100, bottom: 900), -EdgeScroll.fastest / 2, accuracy: 0.001)
        XCTAssertEqual(EdgeScroll.step(y: 900 - EdgeScroll.band / 2, top: 100, bottom: 900), EdgeScroll.fastest / 2, accuracy: 0.001)
    }

    func testJustOutsideTheBandItStops() {
        XCTAssertEqual(EdgeScroll.step(y: EdgeScroll.band, top: 0, bottom: 800), 0)
    }
}
