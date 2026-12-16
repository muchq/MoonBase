@testable import PodcastKit
import XCTest

/// Which screens the tab bar holds.
final class TabsTests: XCTestCase {
    private var library: Library!

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
    }

    func testTheBarStartsWithPodcastsUpNextDownloadsAndSound() throws {
        XCTAssertEqual(try library.tabs(), [.podcasts, .upNext, .downloads, .sound])
    }

    func testAChosenTabIsKept() throws {
        try library.setTab(.transcripts, shown: true)
        try library.setTab(.upNext, shown: false)
        XCTAssertEqual(try library.tabs(), [.podcasts, .downloads, .transcripts, .sound])
    }

    func testPodcastsCanNotBeHidden() throws {
        try library.setTab(.podcasts, shown: false)
        XCTAssertEqual(try library.tabs().first, .podcasts)
    }

    func testHidingEveryOtherTabLeavesPodcasts() throws {
        for tab in AppTab.allCases { try library.setTab(tab, shown: false) }
        XCTAssertEqual(try library.tabs(), [.podcasts])
    }

    /// The bar has one order, whatever order tabs were switched on in.
    func testTabsKeepTheBarsOrder() throws {
        try library.setTab(.upNext, shown: false)
        try library.setTab(.transcripts, shown: true)
        try library.setTab(.upNext, shown: true)
        XCTAssertEqual(try library.tabs(), [.podcasts, .upNext, .downloads, .transcripts, .sound])
    }

    /// A tab saved by a newer version, then gone after a downgrade.
    func testAnUnknownTabIsSkipped() throws {
        try library.setSetting("tabs", to: "podcasts,radio,downloads")
        XCTAssertEqual(try library.tabs(), [.podcasts, .downloads])
    }
}
