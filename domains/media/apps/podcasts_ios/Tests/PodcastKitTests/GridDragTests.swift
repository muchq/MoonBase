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

/// #1887: a podcast held over a folder for a moment is dropped into it.
final class GridDragFilingTests: XCTestCase {
    private var drag = GridDrag()

    override func setUp() {
        drag.begin("a")
    }

    func testHeldOverAFolderForTheDwellHighlightsIt() {
        XCTAssertFalse(drag.hover("f", at: 0) { _ in true })
        XCTAssertFalse(drag.hover("f", at: GridDrag.dwell / 2) { _ in true })
        XCTAssertNil(drag.filing)
        XCTAssertTrue(drag.hover("f", at: GridDrag.dwell) { _ in true })
        XCTAssertEqual(drag.filing, "f")
        XCTAssertFalse(drag.hover("f", at: GridDrag.dwell * 2) { _ in true }, "a held finger reports many times")
        XCTAssertEqual(drag.filing, "f")
    }

    /// A drag across the grid files nothing by accident.
    func testPassingOverAFolderFilesNothing() {
        _ = drag.hover("f", at: 0) { _ in true }
        _ = drag.hover("b", at: GridDrag.dwell / 2) { _ in false }
        XCTAssertFalse(drag.hover("b", at: GridDrag.dwell * 3) { _ in false })
        XCTAssertNil(drag.filing)
    }

    func testLeavingAFolderUnhighlightsIt() {
        _ = drag.hover("f", at: 0) { _ in true }
        _ = drag.hover("f", at: GridDrag.dwell) { _ in true }
        XCTAssertTrue(drag.hover(nil, at: GridDrag.dwell + 0.1) { _ in false })
        XCTAssertNil(drag.filing)
    }

    func testAnotherFolderStartsTheWaitAgain() {
        _ = drag.hover("f", at: 0) { _ in true }
        _ = drag.hover("f", at: GridDrag.dwell) { _ in true }
        XCTAssertTrue(drag.hover("g", at: 2) { _ in true })
        XCTAssertNil(drag.filing)
        XCTAssertFalse(drag.hover("g", at: 2 + GridDrag.dwell / 2) { _ in true })
        XCTAssertTrue(drag.hover("g", at: 2 + GridDrag.dwell) { _ in true })
        XCTAssertEqual(drag.filing, "g")
    }

    func testATileItCantGoIntoIsNeverHighlighted() {
        _ = drag.hover("b", at: 0) { _ in false }
        XCTAssertFalse(drag.hover("b", at: 10) { _ in false })
        XCTAssertNil(drag.filing)
    }

    /// Asked once per tile, not once per frame: answering means scanning the library.
    func testWhetherATileCanBeFiledIntoIsAskedOncePerTile() {
        var asked: [String] = []
        for frame in 0..<60 { _ = drag.hover("f", at: Double(frame) / 60) { asked.append($0); return true } }
        for frame in 0..<60 { _ = drag.hover("b", at: 1 + Double(frame) / 60) { asked.append($0); return false } }
        XCTAssertEqual(asked, ["f", "b"])
        XCTAssertNil(drag.filing)
    }

    func testEndingForgetsTheHighlight() {
        _ = drag.hover("f", at: 0) { _ in true }
        _ = drag.hover("f", at: GridDrag.dwell) { _ in true }
        drag.end()
        XCTAssertNil(drag.filing)
        XCTAssertFalse(drag.hover("f", at: 10) { _ in true }, "no drag, nothing to file")
        XCTAssertNil(drag.filing)
    }
}

/// Which grid drops file a podcast: only a podcast, only onto a folder.
final class ShelfFilingTests: XCTestCase {
    private var shelf: Shelf!
    private var ids: [String: String] = [:]

    override func setUpWithError() throws {
        let library = try Library(database: Database(path: ":memory:"))
        for name in ["A", "B"] { try library.createFolder(named: name) }
        for name in ["x", "y"] { try library.addPodcast(feedURL: URL(string: "https://x.test/\(name)")!, title: name) }
        shelf = Shelf(folders: try library.folders(), podcasts: try library.podcasts())
        for row in shelf.rows {
            switch row {
            case .folder(let entry): ids[entry.folder.name] = row.id
            case .podcast(let podcast): ids[podcast.title] = row.id
            }
        }
    }

    func testAPodcastOntoAFolderIsFiledThere() throws {
        let filed = try XCTUnwrap(shelf.filing(ids["x"]!, into: ids["B"]!))
        XCTAssertEqual(filed.podcast.title, "x")
        XCTAssertEqual(filed.folderID, shelf.folders[1].id)
    }

    func testNothingElseFiles() {
        XCTAssertNil(shelf.filing(ids["A"]!, into: ids["B"]!), "folders don't nest")
        XCTAssertNil(shelf.filing(ids["x"]!, into: ids["y"]!))
        XCTAssertNil(shelf.filing(ids["A"]!, into: ids["x"]!))
        XCTAssertNil(shelf.filing("podcast-999", into: ids["A"]!))
        XCTAssertNil(shelf.filing(ids["x"]!, into: "folder-999"))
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
