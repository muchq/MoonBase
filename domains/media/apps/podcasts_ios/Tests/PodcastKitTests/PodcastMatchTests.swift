import XCTest
@testable import PodcastKit

/// Filtering your podcasts by what is typed: the library's search and the
/// folder picker.
final class PodcastMatchTests: XCTestCase {
    private func podcast(_ id: Int64, _ title: String, author: String? = nil) -> Podcast {
        Podcast(id: id, feedURL: URL(string: "https://x.test/\(id)")!, title: title, author: author, summary: nil,
                artworkURL: nil, validators: Validators(), lastRefreshedAt: nil, autoDownload: false, folderID: nil)
    }

    private lazy var shelf = [
        podcast(1, "The Hoop Collective", author: "Brian Windhorst"),
        podcast(2, "Love All", author: "Kim Clijsters"),
        podcast(3, "Café Society"),
        podcast(4, "Hoops Daily"),
    ]

    private func ids(_ query: String) -> [Int64] { Podcast.matching(query, in: shelf).map(\.id) }

    func testMatchesTitleOrAuthorIgnoringCase() {
        XCTAssertEqual(ids("hoop"), [1, 4])
        XCTAssertEqual(ids("CLIJSTERS"), [2])
    }

    func testIgnoresDiacritics() {
        XCTAssertEqual(ids("cafe"), [3])
    }

    func testEveryWordMustMatchSomewhere() {
        XCTAssertEqual(ids("hoop windhorst"), [1])
        XCTAssertEqual(ids("hoop clijsters"), [])
        XCTAssertEqual(ids("allkim"), [], "a word does not run from the title into the author")
    }

    func testKeepsTheShelfOrder() {
        XCTAssertEqual(Podcast.matching("o", in: shelf.reversed()).map(\.id), [4, 3, 2, 1])
    }

    func testABlankQueryMatchesEverything() {
        XCTAssertEqual(ids(""), [1, 2, 3, 4])
        XCTAssertEqual(ids("  "), [1, 2, 3, 4])
    }
}
