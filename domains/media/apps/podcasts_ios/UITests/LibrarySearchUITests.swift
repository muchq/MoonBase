import XCTest

/// The library's own search field: your podcasts first, then the directory,
/// which needs the network and is not asserted here. Matching is in
/// PodcastKitTests.
final class LibrarySearchUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testTheSearchFieldFindsYourPodcastsFirst() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-demoList", "-noAnimations"]
        app.launch()

        let field = app.searchFields["Search podcasts or add RSS URL"]
        XCTAssertTrue(field.appears(timeout: 10), "the field shows without pulling down")
        field.tap()
        field.typeText("sky")
        XCTAssertTrue(app.staticTexts["Your Podcasts"].appears(timeout: 5))
        XCTAssertTrue(containing("Night Sky", in: app).exists)
        XCTAssertFalse(containing("Slow Cooking", in: app).exists, "non-matches are hidden")
        capture("11-library-search")

        containing("Night Sky", in: app).tap()
        XCTAssertTrue(app.navigationBars["Night Sky"].appears(timeout: 5), "a match opens its podcast")
    }

    func testAFeedURLOpensOnReturnAndBackStaysOnTheLibrary() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-demoList", "-noAnimations"]
        app.launch()

        let field = app.searchFields["Search podcasts or add RSS URL"]
        XCTAssertTrue(field.appears(timeout: 10))
        field.tap()
        field.typeText("https://demo.invalid/feed.xml")
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "past the debounce")], timeout: 2)
        let back = app.navigationBars.buttons["TippyCasts"]
        XCTAssertFalse(back.exists, "a URL does not open as it's typed")
        field.typeText("\n")
        XCTAssertTrue(back.appears(timeout: 5), "Return opens the feed")
        back.tap()
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "past the debounce")], timeout: 2)
        XCTAssertFalse(back.exists, "the preview does not open again")
    }


    /// An episode plays, and opens, from its preview; the library is only
    /// joined by subscribing.
    func testAnEpisodePlaysBeforeSubscribing() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()
        let field = app.searchFields["Search podcasts or add RSS URL"]
        XCTAssertTrue(field.appears(timeout: 10))
        field.tap()
        field.typeText("https://demo.invalid/feed.xml\n")
        let play = app.buttons["Play Slugs"]
        XCTAssertTrue(play.appears(timeout: 10))
        play.tap()
        XCTAssertTrue(app.staticTexts["mini-player-title"].appears(timeout: 5))
        XCTAssertEqual(app.staticTexts["mini-player-title"].label, "Slugs")
        XCTAssertTrue(app.buttons["Pause Slugs"].exists, "its row shows it playing")
        XCTAssertTrue(app.buttons["Subscribe"].exists, "playing doesn't subscribe")
        capture("98-preview-playing")
        app.buttons["Pause Slugs"].tap()

        app.buttons.matching(identifier: "preview-episode").firstMatch.tap()
        XCTAssertTrue(app.buttons["episode-close"].appears(timeout: 5), "a row opens its details")
        XCTAssertTrue(app.staticTexts["Garden Hour"].exists)
        app.buttons["episode-close"].tap()

        app.buttons["Subscribe"].tap()
        XCTAssertTrue(app.staticTexts["Subscribed"].appears(timeout: 5))
        XCTAssertEqual(app.staticTexts["mini-player-title"].label, "Slugs", "subscribing keeps what's playing")
    }

    private func containing(_ text: String, in app: XCUIApplication) -> XCUIElement {
        app.descendants(matching: .any).matching(NSPredicate(format: "label CONTAINS %@", text)).firstMatch
    }

    private func capture(_ screen: String) {
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-\(screen)"
        attachment.lifetime = .keepAlways
        add(attachment)
    }
}
