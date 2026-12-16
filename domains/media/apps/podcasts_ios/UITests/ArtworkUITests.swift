import XCTest

/// The demo library's covers are data URLs, so this needs no network.
final class ArtworkUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    /// The podcast page's header and the mini-player both show the cover
    /// once an episode plays.
    func testTheHeaderAndMiniPlayerShowCoversWhilePlaying() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()

        let artwork = app.images.matching(identifier: "artwork")
        let show = app.descendants(matching: .any).matching(NSPredicate(format: "label CONTAINS %@", "Night Sky")).firstMatch
        XCTAssertTrue(show.waitForExistence(timeout: 10))
        show.tap()
        let play = app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode 6")).firstMatch
        XCTAssertTrue(play.waitForExistence(timeout: 5))
        XCTAssertTrue(artwork.firstMatch.waitForExistence(timeout: 5), "the podcast header shows its cover")

        play.tap()
        XCTAssertTrue(app.staticTexts["mini-player-title"].waitForExistence(timeout: 5))
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "a few player ticks")], timeout: 4)
        let screen = app.windows.firstMatch.frame
        let shown = artwork.allElementsBoundByIndex.map(\.frame).filter { screen.intersects($0) }
        XCTAssertTrue(shown.contains { $0.midY < screen.midY }, "the header keeps its cover: \(shown)")
        XCTAssertTrue(shown.contains { $0.midY > screen.maxY - 150 }, "the mini-player shows the cover: \(shown)")
        app.buttons["Pause"].firstMatch.tap()
    }

    /// A podcast opened from the grid starts with the grid's cover: under
    /// `-artworkDelay` its header's own load takes four seconds.
    func testAPodcastOpenedFromTheGridStartsWithItsCover() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations", "-artworkDelay"]
        app.launch()

        XCTAssertTrue(app.buttons["library-menu"].waitForExistence(timeout: 10))
        app.buttons["library-menu"].tap()
        app.buttons["View as Grid"].tap()
        XCTAssertTrue(app.buttons["Night Sky"].waitForExistence(timeout: 5))
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "the grid's covers load")], timeout: 7)
        app.buttons["Night Sky"].tap()
        XCTAssertTrue(app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode")).firstMatch.waitForExistence(timeout: 2))

        let screen = app.windows.firstMatch.frame
        let deadline = Date().addingTimeInterval(1.5)
        var header = false
        while !header && Date() < deadline {
            header = app.images.matching(identifier: "artwork").allElementsBoundByIndex
                .contains { $0.frame.width > 150 && screen.intersects($0.frame) }
        }
        XCTAssertTrue(header, "the header shows the grid's cover before its own loads")
    }
}
