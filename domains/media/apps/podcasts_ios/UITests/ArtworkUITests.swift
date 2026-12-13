import XCTest

/// The demo library's covers are data URLs, so this needs no network.
final class ArtworkUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    /// Covers load on the library and podcast screens, and stay put while
    /// playback keeps the screen re-rendering.
    func testArtworkShowsAndStaysWhilePlaying() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()

        let artwork = app.images.matching(identifier: "artwork")
        XCTAssertTrue(artwork.firstMatch.waitForExistence(timeout: 10), "library rows show covers")

        let show = app.descendants(matching: .any).matching(NSPredicate(format: "label CONTAINS %@", "Night Sky")).firstMatch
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
}
