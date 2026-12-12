import XCTest

/// Reads and searches the `-demo` library's transcripts, and captures the
/// screens a PR description shows. Parsing, storage, search and the cue
/// that follows playback are in PodcastKitTests.
final class TranscriptUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    /// One launch, paused before it ends: XCUITest failed to terminate an
    /// app left playing when the next test launched.
    func testSearchingPlaysTheHitAndOpensItsTranscript() {
        let app = launch()

        XCTAssertTrue(containing("News", in: app).waitForExistence(timeout: 10))
        app.buttons["library-menu"].tap()
        app.buttons["Search Transcripts"].tap()
        let field = app.searchFields["Words from an episode"]
        XCTAssertTrue(field.waitForExistence(timeout: 5))
        field.tap()
        field.typeText("telescope")
        XCTAssertTrue(containing("your first telescope", in: app).waitForExistence(timeout: 5))
        XCTAssertTrue(containing("looking through a telescope backwards", in: app).exists, "across podcasts")
        capture("09-transcript-search")

        containing("your first telescope", in: app).tap()
        let playing = app.staticTexts["mini-player-title"]
        XCTAssertTrue(playing.waitForExistence(timeout: 5), "the hit plays")
        XCTAssertTrue(playing.label.hasPrefix("Episode 6"), "the hit's episode: \(playing.label)")
        app.buttons["Pause"].tap()
        XCTAssertTrue(app.buttons["Skip Back"].exists && app.buttons["Skip Forward"].exists, "the mini-player skips")
        capture("12-mini-player")

        playing.tap()
        XCTAssertTrue(app.buttons["Transcript"].waitForExistence(timeout: 5))
        app.buttons["Transcript"].tap()
        XCTAssertTrue(containing("A six-inch Dobsonian", in: app).waitForExistence(timeout: 5))
        XCTAssertTrue(containing("Maya", in: app).exists, "speakers are shown")
        capture("10-transcript")
    }

    /// The seeded demo library, animations off.
    private func launch() -> XCUIApplication {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()
        return app
    }

    /// Rows combine their texts into one label, so match within it.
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
