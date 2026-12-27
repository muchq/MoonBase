@testable import PodcastKit
import XCTest

final class LibraryLayoutTests: XCTestCase {
    private func library() throws -> Library { try Library(database: Database(path: ":memory:")) }

    func testANewLibraryStartsAsAGrid() throws {
        XCTAssertEqual(try library().libraryLayout(), .grid)
    }

    /// Every version has saved the layout at launch, so anyone updating has one.
    func testASavedListStaysAList() throws {
        let library = try library()
        try library.setSetting(.libraryLayout, to: "list")
        XCTAssertEqual(try library.libraryLayout(), .list)
    }

    func testTheChosenLayoutIsKept() throws {
        let library = try library()
        for layout in [LibraryLayout.list, .grid] {
            try library.setLibraryLayout(layout)
            XCTAssertEqual(try library.libraryLayout(), layout)
        }
    }
}
