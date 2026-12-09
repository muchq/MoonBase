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

    func testReorderingFoldersByDraggingWithoutEditMode() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo"]
        app.launch()

        XCTAssertTrue(text("Comedy", in: app).waitForExistence(timeout: 10))
        XCTAssertFalse(app.buttons["Edit"].exists, "no edit mode: rows drag directly")
        XCTAssertLessThan(text("News", in: app).frame.minY, text("Comedy", in: app).frame.minY, "seeded order")
        drag(text("Comedy", in: app), onto: text("News", in: app))
        capture("07-reorder")
        XCTAssertLessThan(text("Comedy", in: app).frame.minY, text("News", in: app).frame.minY)
    }

    func testDraggingAndSortingUnfiledPodcasts() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo"]
        app.launch()

        XCTAssertTrue(text("Night Sky", in: app).waitForExistence(timeout: 10))
        drag(text("Night Sky", in: app), onto: text("Slow Cooking", in: app))
        capture("09-unfiled-drag")
        assertOrder(["Night Sky", "Slow Cooking", "Trail Miles"], in: app)
        drag(text("Trail Miles", in: app), onto: text("Night Sky", in: app))
        assertOrder(["Trail Miles", "Night Sky", "Slow Cooking"], in: app)

        app.buttons["library-menu"].tap()
        app.buttons["Sort Unfiled A–Z"].tap()
        assertOrder(["Night Sky", "Slow Cooking", "Trail Miles"], in: app)
    }

    func testDiagnosticUnfiledDragVariants() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo"]
        app.launch()

        XCTAssertTrue(text("Night Sky", in: app).waitForExistence(timeout: 10))
        continueAfterFailure = true
        let source = text("Night Sky", in: app)
        let target = text("Slow Cooking", in: app)
        NSLog("diag source=\(source.elementType.rawValue) \(source.frame) label=\(source.label)")
        NSLog("diag comedy=\(text("Comedy", in: app).elementType.rawValue) \(text("Comedy", in: app).frame)")
        NSLog("diag tree=\(app.debugDescription)")
        source.coordinate(withNormalizedOffset: CGVector(dx: 0.1, dy: 0.5))
            .press(forDuration: 0.6, thenDragTo: target.coordinate(withNormalizedOffset: CGVector(dx: 0.1, dy: 0.1)),
                   withVelocity: .default, thenHoldForDuration: 1.0)
        capture("11-variant-drag")
        assertOrder(["Night Sky", "Slow Cooking", "Trail Miles"], in: app)
    }

    func testDraggingPodcastsInsideAFolder() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo"]
        app.launch()

        XCTAssertTrue(text("News", in: app).waitForExistence(timeout: 10))
        text("News", in: app).tap()
        XCTAssertTrue(text("World in Ten", in: app).waitForExistence(timeout: 5))
        assertOrder(["Morning Brief", "The Long Read", "World in Ten"], in: app)
        drag(text("World in Ten", in: app), onto: text("Morning Brief", in: app))
        assertOrder(["World in Ten", "Morning Brief", "The Long Read"], in: app)
    }

    func testAddPodcastsListsAlphabeticallyAndSearches() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo"]
        app.launch()

        XCTAssertTrue(text("Tech", in: app).waitForExistence(timeout: 10))
        text("Tech", in: app).tap()
        app.buttons["folder-menu"].tap()
        app.buttons["Add Podcasts…"].tap()
        XCTAssertTrue(text("Night Sky", in: app).waitForExistence(timeout: 5))
        assertOrder(["Dad Joke Theory", "Morning Brief", "Night Sky", "Slow Cooking"], in: app)

        app.searchFields.firstMatch.tap()
        app.searchFields.firstMatch.typeText("sky")
        XCTAssertTrue(text("Night Sky", in: app).waitForExistence(timeout: 5))
        XCTAssertFalse(text("Slow Cooking", in: app).exists)
    }

    func testLongPressingAPodcastOffersItsActions() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo"]
        app.launch()

        XCTAssertTrue(text("Slow Cooking", in: app).waitForExistence(timeout: 10))
        text("Slow Cooking", in: app).press(forDuration: 1.0)
        XCTAssertTrue(app.buttons["Unsubscribe"].waitForExistence(timeout: 5))
        XCTAssertTrue(app.buttons["Move to Folder"].exists)
        capture("08-podcast-menu")
        app.buttons["Unsubscribe"].tap()
        XCTAssertTrue(text("Night Sky", in: app).waitForExistence(timeout: 5))
        XCTAssertFalse(text("Slow Cooking", in: app).exists)
    }

    func testLongPressingAFolderOffersItsActions() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo"]
        app.launch()

        XCTAssertTrue(text("News", in: app).waitForExistence(timeout: 10))
        text("News", in: app).press(forDuration: 1.0)
        XCTAssertTrue(app.buttons["Rename"].waitForExistence(timeout: 5))
        XCTAssertTrue(app.buttons["Delete Folder"].exists)
        app.buttons["Delete Folder"].tap()
        XCTAssertTrue(text("Its podcasts stay in your library, unfiled.", in: app).waitForExistence(timeout: 5))
    }

    /// Long-press, then drag into `target`'s slot. The drop lands past the
    /// target's midpoint in the direction of travel, as a hand would; its
    /// exact center is where the rows trade, and either outcome is possible.
    private func drag(_ element: XCUIElement, onto target: XCUIElement) {
        let up = target.frame.midY < element.frame.midY
        let to = target.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: up ? 0.2 : 0.8))
        element.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.5))
            .press(forDuration: 1.0, thenDragTo: to, withVelocity: .slow, thenHoldForDuration: 0.5)
    }

    /// Rows appear top to bottom in this order.
    private func assertOrder(_ labels: [String], in app: XCUIApplication, line: UInt = #line) {
        XCTAssertTrue(text(labels[0], in: app).waitForExistence(timeout: 5), line: line)
        let tops = labels.map { text($0, in: app).frame.minY }
        XCTAssertEqual(tops, tops.sorted(), "\(labels)", line: line)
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
