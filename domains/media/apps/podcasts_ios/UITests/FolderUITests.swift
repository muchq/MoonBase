import XCTest

/// Drives the seeded `-demo` library through filing, and captures the
/// screens a PR description shows. Library rules are in PodcastKitTests.
final class FolderUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testFilingPodcastsInAFolder() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo"]
        app.launch()

        XCTAssertTrue(text("Tech", in: app).waitForExistence(timeout: 10))
        XCTAssertTrue(text("Slow Cooking", in: app).exists, "unfiled podcasts follow the folders")
        capture("01-library")

        text("Tech", in: app).tap()
        XCTAssertTrue(text("Compile Time", in: app).waitForExistence(timeout: 5))
        capture("02-folder")

        app.buttons["folder-menu"].tap()
        app.buttons["Add Podcasts…"].tap()
        XCTAssertTrue(text("Night Sky", in: app).waitForExistence(timeout: 5))
        text("Night Sky", in: app).tap()
        text("Trail Miles", in: app).tap()
        capture("03-add-podcasts")
        app.buttons["Add 2"].tap()
        XCTAssertTrue(text("Night Sky", in: app).waitForExistence(timeout: 5))
        XCTAssertTrue(text("Trail Miles", in: app).exists)

        text("Compile Time", in: app).tap()
        XCTAssertTrue(text("Two Engineers", in: app).waitForExistence(timeout: 5))
        capture("04-podcast")

        app.navigationBars.buttons.element(boundBy: 0).tap()
        app.navigationBars.buttons.element(boundBy: 0).tap()
        XCTAssertTrue(text("News", in: app).waitForExistence(timeout: 5))
        XCTAssertFalse(text("Night Sky", in: app).exists, "filed podcasts leave the unfiled list")
        text("News", in: app).swipeLeft()
        app.buttons["Delete Folder"].tap()
        XCTAssertTrue(text("Its podcasts stay in your library, unfiled.", in: app).waitForExistence(timeout: 5))
        capture("05-delete-folder")
    }

    func testATakenFolderNameCannotBeSaved() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo"]
        app.launch()

        XCTAssertTrue(text("News", in: app).waitForExistence(timeout: 10))
        app.buttons["library-menu"].tap()
        app.buttons["New Folder"].tap()
        let alert = app.alerts["New Folder"]
        XCTAssertTrue(alert.waitForExistence(timeout: 5))
        alert.textFields.firstMatch.typeText("news")
        XCTAssertFalse(alert.buttons["Save"].isEnabled)
        capture("06-name-taken")
        alert.textFields.firstMatch.typeText(" 2")
        XCTAssertTrue(alert.buttons["Save"].isEnabled)
        alert.buttons["Save"].tap()
        XCTAssertTrue(text("news 2", in: app).waitForExistence(timeout: 5))
    }

    func testReorderingFolders() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo"]
        app.launch()

        XCTAssertTrue(text("Comedy", in: app).waitForExistence(timeout: 10))
        XCTAssertLessThan(text("News", in: app).frame.minY, text("Comedy", in: app).frame.minY, "seeded order")
        app.buttons["Edit"].tap()
        let handle = app.cells.containing(NSPredicate(format: "label BEGINSWITH %@", "Comedy")).firstMatch
            .buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Reorder")).firstMatch
        XCTAssertTrue(handle.waitForExistence(timeout: 5))
        handle.press(forDuration: 0.5, thenDragTo: text("News", in: app), withVelocity: .slow, thenHoldForDuration: 0.5)
        capture("07-reorder")
        app.buttons["Done"].tap()
        XCTAssertLessThan(text("Comedy", in: app).frame.minY, text("News", in: app).frame.minY)
    }

    /// A row's text, alone or as the start of the row's combined label.
    private func text(_ label: String, in app: XCUIApplication) -> XCUIElement {
        app.descendants(matching: .any)
            .matching(NSPredicate(format: "label == %@ OR label BEGINSWITH %@", label, label + ","))
            .firstMatch
    }

    private func capture(_ screen: String) {
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-\(screen)"
        attachment.lifetime = .keepAlways
        add(attachment)
    }
}
