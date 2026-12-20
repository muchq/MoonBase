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

    func testPlaylistsCanBePinnedReorderedAndHiddenIndependentlyOfUpNext() throws {
        XCTAssertFalse(try library.tabs().contains(.playlists))
        try library.setTabOrder([.podcasts, .playlists, .upNext])
        try library.setTab(.playlists, shown: true)
        XCTAssertEqual(try library.tabs(), [.podcasts, .playlists, .upNext, .downloads, .sound])
        library.selectTab(.playlists)
        XCTAssertEqual(library.lastTab(), .playlists)
        try library.setTab(.playlists, shown: false)
        XCTAssertEqual(library.lastTab(), .podcasts)
        XCTAssertEqual(try library.tabs(), AppTab.defaults)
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

    /// A tab from a newer version survives a change made by this one, so it's
    /// still there after upgrading again.
    func testAnUnknownTabSurvivesAChange() throws {
        try library.setSetting("tabs", to: "podcasts,radio,downloads")
        try library.setTab(.transcripts, shown: true)
        try library.setTab(.downloads, shown: false)
        let saved = try XCTUnwrap(library.setting("tabs")).split(separator: ",").map(String.init)
        XCTAssertEqual(Set(saved), ["podcasts", "radio", "transcripts"])
    }

    func testTheOrderStartsAsTheBarsAndListsHiddenTabsToo() throws {
        XCTAssertEqual(try library.tabOrder(), AppTab.allCases)
    }

    func testTabsCanBeReordered() throws {
        try library.setTabOrder([.sound, .podcasts, .downloads, .upNext, .transcripts, .steps])
        XCTAssertEqual(try library.tabs(), [.sound, .podcasts, .downloads, .upNext])
    }

    /// A hidden tab keeps its place, so switching it on puts it where it was dragged.
    func testATabSwitchedOnTakesItsPlaceInTheOrder() throws {
        try library.setTabOrder([.transcripts, .podcasts, .upNext, .downloads, .sound, .steps])
        try library.setTab(.transcripts, shown: true)
        XCTAssertEqual(try library.tabs().first, .transcripts)
    }

    /// A tab from an update joins the end of an order saved before it.
    func testATabMissingFromTheOrderJoinsTheEnd() throws {
        try library.setSetting("tab_order", to: "sound,podcasts")
        XCTAssertEqual(try library.tabOrder(), [.sound, .podcasts, .upNext, .downloads, .transcripts, .steps, .music, .playlists])
    }

    /// As with the shown tabs: a newer version's tab is still there after upgrading again.
    func testAnUnknownTabSurvivesAReorder() throws {
        try library.setSetting("tab_order", to: "radio,sound,podcasts")
        XCTAssertEqual(try library.tabOrder().first, .sound)
        try library.setTabOrder([.podcasts, .sound, .upNext, .downloads, .transcripts, .steps])
        let saved = try XCTUnwrap(library.setting("tab_order")).split(separator: ",").map(String.init)
        XCTAssertTrue(saved.contains("radio"), "\(saved)")
        XCTAssertEqual(try library.tabOrder().first, .podcasts)
    }

    func testStepsIsOptionalAndOffAtFirst() {
        XCTAssertTrue(AppTab.steps.isOptional)
        XCTAssertFalse(AppTab.defaults.contains(.steps))
    }
}
