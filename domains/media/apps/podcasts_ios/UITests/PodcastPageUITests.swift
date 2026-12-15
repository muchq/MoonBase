import XCTest

/// A podcast's page opens with the show itself: cover, name, host, and what
/// it's about, a few lines until More opens it.
final class PodcastPageUITests: XCTestCase {
    override func setUp() {
        continueAfterFailure = false
    }

    func testAPodcastPageOpensWithWhatTheShowIsAbout() {
        let app = open("Night Sky")

        let summary = app.descendants(matching: .any)["podcast-summary"]
        XCTAssertTrue(summary.waitForExistence(timeout: 5), "the page says what the show is about")
        XCTAssertTrue(app.links["our site"].exists, "a link in it stays a link")
        let folded = summary.frame.height
        let toggle = app.buttons["podcast-summary-toggle"]
        XCTAssertEqual(toggle.label, "More")
        toggle.tap()
        XCTAssertTrue(waitUntil { summary.frame.height > folded + 20 }, "More shows all of it")
        XCTAssertEqual(toggle.label, "Less")

        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-32-podcast-page"
        attachment.lifetime = .keepAlways
        add(attachment)

        toggle.tap()
        XCTAssertTrue(waitUntil { abs(summary.frame.height - folded) < 2 }, "Less folds it again")
        XCTAssertEqual(toggle.label, "More", "folding again keeps the way back open")
    }

    func testAShortSummaryHasNothingToUnfold() {
        let app = open("Slow Cooking")

        XCTAssertTrue(app.descendants(matching: .any)["podcast-summary"].waitForExistence(timeout: 5))
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "laid out")], timeout: 1)
        XCTAssertFalse(app.buttons["podcast-summary-toggle"].exists, "no More for a line that fits")
    }

    private func open(_ show: String) -> XCUIApplication {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()
        let row = app.descendants(matching: .any)
            .matching(NSPredicate(format: "label == %@ OR label BEGINSWITH %@", show, show + ",")).firstMatch
        XCTAssertTrue(row.waitForExistence(timeout: 10))
        row.tap()
        return app
    }

    private func waitUntil(timeout: TimeInterval = 5, _ condition: () -> Bool) -> Bool {
        let deadline = Date().addingTimeInterval(timeout)
        while !condition() {
            if Date() > deadline { return false }
            RunLoop.current.run(until: Date().addingTimeInterval(0.25))
        }
        return true
    }
}
