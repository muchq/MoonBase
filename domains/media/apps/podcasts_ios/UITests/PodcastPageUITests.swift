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

    /// The ⋯ menu opens the show's settings; a choice there sticks.
    func testThePodcastMenuOpensTheShowsSettings() {
        let app = open("Night Sky")

        XCTAssertTrue(app.buttons["podcast-menu"].waitForExistence(timeout: 5))
        app.buttons["podcast-menu"].tap()
        XCTAssertTrue(app.buttons["Podcast Settings…"].waitForExistence(timeout: 5))
        XCTAssertFalse(app.buttons["Download New Episodes"].exists, "moved out of the menu")
        app.buttons["Podcast Settings…"].tap()

        // The page under the sheet has the same title; only the sheet's bar has Done.
        XCTAssertTrue(app.navigationBars["Night Sky"].buttons["Done"].waitForExistence(timeout: 5), "titled with the show")
        XCTAssertTrue(app.switches["Download New Episodes"].exists)
        let speed = app.buttons["podcast-speed"]
        XCTAssertTrue(speed.exists)
        XCTAssertTrue(app.buttons["podcast-delete-played"].exists)
        speed.tap()
        XCTAssertTrue(app.buttons["1.5×"].waitForExistence(timeout: 5))
        app.buttons["1.5×"].tap()
        XCTAssertTrue(waitUntil { speed.label.contains("1.5×") || (speed.value as? String) == "1.5×" }, "\(speed.label)")

        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-42-podcast-settings"
        attachment.lifetime = .keepAlways
        add(attachment)

        app.buttons["Done"].tap()
        app.buttons["podcast-menu"].tap()
        app.buttons["Podcast Settings…"].tap()
        XCTAssertTrue(app.buttons["podcast-speed"].waitForExistence(timeout: 5))
        let reopened = app.buttons["podcast-speed"]
        XCTAssertTrue(reopened.label.contains("1.5×") || (reopened.value as? String) == "1.5×", "kept: \(reopened.label)")
        app.buttons["Done"].tap()

        // The player's speed button changes the show's own speed, and the sheet shows it.
        let play = app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode 6")).firstMatch
        XCTAssertTrue(play.waitForExistence(timeout: 5))
        play.tap()
        XCTAssertTrue(app.staticTexts["mini-player-title"].waitForExistence(timeout: 5))
        app.staticTexts["mini-player-title"].tap()
        let playerSpeed = app.buttons["player-speed"]
        XCTAssertTrue(playerSpeed.waitForExistence(timeout: 5))
        XCTAssertEqual(playerSpeed.label, "1.5×", "plays at the show's own speed")
        playerSpeed.tap()
        XCTAssertTrue(waitUntil { playerSpeed.label == "1.8×" }, playerSpeed.label)
        app.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.12))
            .press(forDuration: 0.1, thenDragTo: app.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.95)))
        XCTAssertTrue(app.buttons["podcast-menu"].waitForExistence(timeout: 5))
        app.buttons["podcast-menu"].tap()
        app.buttons["Podcast Settings…"].tap()
        let changed = app.buttons["podcast-speed"]
        XCTAssertTrue(changed.waitForExistence(timeout: 5))
        XCTAssertTrue(changed.label.contains("1.8×") || (changed.value as? String) == "1.8×", "not stale: \(changed.label)")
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
