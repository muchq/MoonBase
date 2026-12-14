import XCTest

/// The library's title, and About and Settings from its menu. That settings
/// persist across launches is in PodcastKitTests; the demo library is new
/// on every launch.
final class SettingsUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testTheLibraryIsTitledWithTheAppsNameAndIcon() {
        let app = launch()
        let title = app.descendants(matching: .any)["library-title"]
        XCTAssertTrue(title.waitForExistence(timeout: 10))
        XCTAssertEqual(title.label, "TippyCasts")
        XCTAssertFalse(app.staticTexts["Podcasts"].exists)
        capture("18-library-title")
    }

    /// One title, large and leading, level with the menu: no system title, large or inline, beside it.
    func testTheLibraryTitleAppearsOnceAtTheLeadingEdge() {
        let app = launch()
        let title = app.descendants(matching: .any)["library-title"]
        XCTAssertTrue(title.waitForExistence(timeout: 10))
        let width = app.windows.firstMatch.frame.width
        let named = app.descendants(matching: .any).matching(NSPredicate(format: "label == 'TippyCasts'"))
        XCTAssertLessThan(title.frame.minX, width / 4, "title at \(title.frame)")
        let menu = app.buttons["library-menu"].frame
        XCTAssertEqual(title.frame.midY, menu.midY, accuracy: 8, "title at \(title.frame), menu at \(menu)")
        let around = title.frame.insetBy(dx: -4, dy: -4)
        for i in 0..<named.count {
            let frame = named.element(boundBy: i).frame
            XCTAssertTrue(around.contains(frame), "a second TippyCasts at \(frame), title at \(title.frame)")
        }
    }

    func testAboutShowsTheVersion() throws {
        let app = launch()
        openMenu(app, "About")
        let version = app.staticTexts["about-version"]
        XCTAssertTrue(version.waitForExistence(timeout: 5))
        XCTAssertNotNil(version.label.wholeMatch(of: /Version \d+(\.\d+)+ \(\d+\)/), version.label)
        XCTAssertTrue(app.staticTexts["TippyCasts"].exists)
        capture("16-about")
    }

    func testSettingsKeepWhatYouChoose() {
        let app = launch()
        openMenu(app, "Settings")
        XCTAssertTrue(app.buttons["Import OPML"].waitForExistence(timeout: 5))
        XCTAssertTrue(app.buttons["Export OPML"].waitForExistence(timeout: 5))

        app.buttons["settings-speed"].tap()
        app.buttons["1.5×"].tap()
        let deletes = app.switches["Delete downloads once played"]
        let autoDownloads = app.switches["Auto-download new podcasts"]
        XCTAssertEqual(deletes.value as? String, "0")
        XCTAssertEqual(autoDownloads.value as? String, "0")
        flip(deletes)
        flip(autoDownloads)
        capture("17-settings")
        app.buttons["Done"].tap()

        openMenu(app, "Settings")
        let speed = app.buttons["settings-speed"]
        XCTAssertTrue(speed.waitForExistence(timeout: 5))
        let shown = "\(speed.label) \(speed.value as? String ?? "")"
        XCTAssertTrue(shown.contains("1.5×"), shown)
        XCTAssertEqual(app.switches["Delete downloads once played"].value as? String, "1")
        XCTAssertEqual(app.switches["Auto-download new podcasts"].value as? String, "1")
    }

    /// Each choice reaches the library, animating once Settings closes; the
    /// demo has a photo already chosen. The screenshots show what's drawn.
    func testEachBackgroundChoiceReachesTheLibrary() {
        let app = launch()
        let background = app.descendants(matching: .any)["library-background"]
        XCTAssertTrue(background.waitForExistence(timeout: 10))
        XCTAssertEqual(background.value as? String, "none")
        for (name, kind, shot) in [("Photo", "photo", "19-background-photo"), ("Fractals", "fractal", "20-background-fractal"),
                                   ("Landscape", "landscape", "21-background-landscape"), ("Deep Space", "space", "22-background-space")] {
            chooseBackground(app, name)
            // Settings' sheet held it still until gone.
            wait(for: [expectation(for: NSPredicate(format: "value == %@", kind), evaluatedWith: background)], timeout: 5)
            capture(shot)
        }
        chooseBackground(app, "None")
        XCTAssertEqual(background.value as? String, "none")
    }

    func testReduceMotionHoldsAnimationsStill() {
        let app = launch(["-reduceMotion"])
        chooseBackground(app, "Deep Space")
        XCTAssertEqual(app.descendants(matching: .any)["library-background"].value as? String, "space, still")
    }

    private func chooseBackground(_ app: XCUIApplication, _ name: String) {
        openMenu(app, "Settings")
        let picker = app.buttons["settings-background"]
        XCTAssertTrue(picker.waitForExistence(timeout: 5))
        picker.tap()
        XCTAssertTrue(app.buttons[name].waitForExistence(timeout: 5))
        app.buttons[name].tap()
        app.buttons["Done"].tap()
    }

    func testTheMenuOffersSettingsNotImport() {
        let app = launch()
        XCTAssertTrue(app.buttons["library-menu"].waitForExistence(timeout: 10))
        app.buttons["library-menu"].tap()
        XCTAssertTrue(app.buttons["Settings"].waitForExistence(timeout: 5))
        XCTAssertFalse(app.buttons["Import OPML"].exists)
    }

    /// The switch sits at the row's trailing edge; the label doesn't toggle it.
    private func flip(_ toggle: XCUIElement) {
        toggle.coordinate(withNormalizedOffset: CGVector(dx: 0.93, dy: 0.5)).tap()
    }

    private func openMenu(_ app: XCUIApplication, _ item: String) {
        XCTAssertTrue(app.buttons["library-menu"].waitForExistence(timeout: 10))
        app.buttons["library-menu"].tap()
        XCTAssertTrue(app.buttons[item].waitForExistence(timeout: 5))
        app.buttons[item].tap()
    }

    /// The seeded demo library, animations off.
    private func launch(_ extra: [String] = []) -> XCUIApplication {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"] + extra
        app.launch()
        return app
    }

    private func capture(_ screen: String) {
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-\(screen)"
        attachment.lifetime = .keepAlways
        add(attachment)
    }
}
