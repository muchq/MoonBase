import XCTest
@testable import PodcastKit

/// The library is one list, folders then unfiled podcasts, and one drag
/// reorders it: SwiftUI fires only the first of two `onMove`s in a List.
final class LibraryRowsTests: XCTestCase {
    private var library: Library!
    private var shelf: Shelf { Shelf(folders: try! library.folders(), podcasts: try! library.podcasts()) }

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
        for name in ["A", "B"] { try library.createFolder(named: name) }
        for name in ["x", "y", "z"] { try library.addPodcast(feedURL: URL(string: "https://x.test/\(name)")!, title: name) }
    }

    /// Applies a drag the way the library screen does.
    private func drag(_ offsets: IndexSet, to destination: Int) throws {
        let order = shelf.moving(offsets, to: destination)
        try library.reorderFolders(order.folders)
        try library.reorderPodcasts(order.unfiled)
    }

    private var names: [String] {
        shelf.rows.map {
            switch $0 {
            case .folder(let entry): entry.folder.name
            case .podcast(let podcast): podcast.title
            }
        }
    }

    func testRowsAreFoldersThenUnfiledPodcasts() {
        XCTAssertEqual(names, ["A", "B", "x", "y", "z"])
        XCTAssertEqual(Set(shelf.rows.map(\.id)).count, 5, "a folder and a podcast may share a numeric id")
    }

    func testDraggingAnUnfiledPodcast() throws {
        try drag([4], to: 2)
        XCTAssertEqual(names, ["A", "B", "z", "x", "y"])
        try drag([2], to: 5)
        XCTAssertEqual(names, ["A", "B", "x", "y", "z"])
    }

    func testDraggingAFolder() throws {
        try drag([1], to: 0)
        XCTAssertEqual(names, ["B", "A", "x", "y", "z"])
    }

    func testAPodcastDroppedAmongFoldersGoesFirstInUnfiled() throws {
        try drag([3], to: 0)
        XCTAssertEqual(names, ["A", "B", "y", "x", "z"])
    }

    /// The grid's drag: a tile held over another takes its place.
    private func drag(_ name: String, onto target: String) throws {
        let id = { (name: String) in self.shelf.rows[self.names.firstIndex(of: name)!].id }
        let order = try XCTUnwrap(shelf.moving(id(name), onto: id(target)))
        try library.reorderFolders(order.folders)
        try library.reorderPodcasts(order.unfiled)
    }

    func testATileDraggedForwardOntoAnotherTakesItsPlace() throws {
        try drag("x", onto: "z")
        XCTAssertEqual(names, ["A", "B", "y", "z", "x"])
    }

    func testATileDraggedBackOntoAnotherTakesItsPlace() throws {
        try drag("z", onto: "x")
        XCTAssertEqual(names, ["A", "B", "z", "x", "y"])
    }

    func testAFolderDraggedOntoAPodcastGoesLastInFolders() throws {
        try drag("A", onto: "y")
        XCTAssertEqual(names, ["B", "A", "x", "y", "z"])
    }

    func testATileGoneMidDragMovesNothing() {
        XCTAssertNil(shelf.moving("podcast-999", onto: shelf.rows[0].id))
        XCTAssertNil(shelf.moving(shelf.rows[0].id, onto: "podcast-999"))
    }

    func testAnArrayElementDroppedOntoAnother() {
        XCTAssertEqual(["a", "b", "c"].moving(0, onto: 2), ["b", "c", "a"])
        XCTAssertEqual(["a", "b", "c"].moving(2, onto: 0), ["c", "a", "b"])
        XCTAssertEqual(["a", "b", "c"].moving(1, onto: 1), ["a", "b", "c"])
    }

    func testAFolderDroppedAmongPodcastsGoesLastInFolders() throws {
        try drag([0], to: 5)
        XCTAssertEqual(names, ["B", "A", "x", "y", "z"])
    }

    func testMovingFollowsOnMoveArithmetic() {
        XCTAssertEqual(["a", "b", "c"].moving([0], to: 2), ["b", "a", "c"])
        XCTAssertEqual(["a", "b", "c"].moving([0], to: 3), ["b", "c", "a"])
        XCTAssertEqual(["a", "b", "c"].moving([2], to: 0), ["c", "a", "b"])
        XCTAssertEqual(["a", "b", "c", "d"].moving([0, 2], to: 4), ["b", "d", "a", "c"])
        XCTAssertEqual(["a", "b", "c", "d"].moving([1, 3], to: 0), ["b", "d", "a", "c"])
    }

    func testAFolderTileShowsItsFirstFourPodcasts() throws {
        let folder = try library.folders()[0].id
        let ids = try ["p", "q", "r", "s", "t"].map { (name: String) in
            try library.addPodcast(feedURL: URL(string: "https://x.test/\(name)")!, title: name)
        }
        try library.move(podcastIDs: ids.reversed(), to: folder)
        try library.reorderPodcasts(ids.reversed())
        XCTAssertEqual(shelf.folders[0].cover.map(\.title), ["t", "s", "r", "q"], "in the folder's order")
        XCTAssertEqual(shelf.folders[1].cover.map(\.title), [], "an empty folder has none")
    }
}
