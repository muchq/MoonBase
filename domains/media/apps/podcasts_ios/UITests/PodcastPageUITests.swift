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
        XCTAssertTrue(summary.appears(timeout: 5), "the page says what the show is about")
        XCTAssertTrue(app.links["our site"].exists, "a link in it stays a link")
        let folded = summary.frame.height
        let toggle = app.buttons["podcast-summary-toggle"]
        XCTAssertEqual(toggle.label, "More")
        toggle.tap()
        XCTAssertTrue(waitUntil { summary.frame.height > folded + 20 }, "More shows all of it")
        XCTAssertEqual(toggle.label, "Less")

        capture("32-podcast-page")

        toggle.tap()
        XCTAssertTrue(waitUntil { abs(summary.frame.height - folded) < 2 }, "Less folds it again")
        XCTAssertEqual(toggle.label, "More", "folding again keeps the way back open")

        // A short summary has nothing to unfold.
        app.navigationBars.buttons.element(boundBy: 0).tap()
        let short = app.descendants(matching: .any)
            .matching(NSPredicate(format: "label == %@ OR label BEGINSWITH %@", "Slow Cooking", "Slow Cooking,")).firstMatch
        XCTAssertTrue(short.appears(timeout: 5))
        short.tap()
        XCTAssertTrue(app.navigationBars["Slow Cooking"].appears(timeout: 5))
        XCTAssertTrue(summary.appears(timeout: 5))
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "laid out")], timeout: 1)
        XCTAssertFalse(toggle.exists, "no More for a line that fits")
    }

    /// The ⋯ menu opens the show's settings; a choice there sticks.
    func testThePodcastMenuOpensTheShowsSettings() {
        let app = open("Night Sky")

        XCTAssertTrue(app.buttons["podcast-menu"].appears(timeout: 5))
        app.buttons["podcast-menu"].tap()
        XCTAssertTrue(app.buttons["Podcast Settings…"].appears(timeout: 5))
        // The same menu as every tab's: Settings and About first.
        XCTAssertTrue(app.buttons["Settings"].exists, "the podcast menu has Settings")
        XCTAssertTrue(app.buttons["About"].exists, "the podcast menu has About")
        XCTAssertFalse(app.buttons["Download New Episodes"].exists, "moved out of the menu")
        app.buttons["Podcast Settings…"].tap()

        // The page under the sheet has the same title; only the sheet's bar has the back button.
        XCTAssertTrue(app.navigationBars["Night Sky"].buttons["podcast-settings-close"].appears(timeout: 5), "titled with the show")
        XCTAssertFalse(app.navigationBars.buttons["Done"].exists, "Podcast Settings still has Done")
        XCTAssertTrue(app.switches["Download New Episodes"].exists)
        let speed = app.buttons["podcast-speed"]
        XCTAssertTrue(speed.exists)
        XCTAssertTrue(app.buttons["podcast-delete-played"].exists)
        let transcribes = app.buttons["podcast-auto-transcribe"]
        XCTAssertTrue(transcribes.exists)
        transcribes.tap()
        XCTAssertTrue(app.buttons["Always"].appears(timeout: 5))
        app.buttons["Always"].tap()
        XCTAssertTrue(waitUntil { transcribes.label.contains("Always") || (transcribes.value as? String) == "Always" },
                      "\(transcribes.label)")
        speed.tap()
        XCTAssertTrue(app.buttons["1.5×"].appears(timeout: 5))
        app.buttons["1.5×"].tap()
        XCTAssertTrue(waitUntil { speed.label.contains("1.5×") || (speed.value as? String) == "1.5×" }, "\(speed.label)")

        capture("42-podcast-settings")

        app.closeSheet("podcast-settings-close")
        app.buttons["podcast-menu"].tap()
        app.buttons["Podcast Settings…"].tap()
        XCTAssertTrue(app.buttons["podcast-speed"].appears(timeout: 5))
        let reopened = app.buttons["podcast-speed"]
        XCTAssertTrue(reopened.label.contains("1.5×") || (reopened.value as? String) == "1.5×", "kept: \(reopened.label)")
        app.closeSheet("podcast-settings-close")

        // The player's speed button changes the show's own speed, and the sheet shows it.
        let play = app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode 6")).firstMatch
        XCTAssertTrue(play.appears(timeout: 5))
        play.tap()
        XCTAssertTrue(app.staticTexts["mini-player-title"].appears(timeout: 5))
        app.staticTexts["mini-player-title"].tap()
        let playerSpeed = app.buttons["player-speed"]
        XCTAssertTrue(playerSpeed.appears(timeout: 5))
        XCTAssertEqual(playerSpeed.label, "1.5×", "plays at the show's own speed")
        playerSpeed.tap()
        XCTAssertTrue(waitUntil { playerSpeed.label == "1.8×" }, playerSpeed.label)
        app.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.12))
            .press(forDuration: 0.1, thenDragTo: app.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.95)))
        XCTAssertTrue(app.buttons["podcast-menu"].appears(timeout: 5))
        app.buttons["podcast-menu"].tap()
        app.buttons["Podcast Settings…"].tap()
        let changed = app.buttons["podcast-speed"]
        XCTAssertTrue(changed.appears(timeout: 5))
        XCTAssertTrue(changed.label.contains("1.8×") || (changed.value as? String) == "1.8×", "not stale: \(changed.label)")
    }

    /// Asks first, with how many; after, there are none left to download.
    func testPodcastSettingsDownloadsEverythingUnplayed() {
        let app = open("Night Sky", "-demoDownloads")
        XCTAssertTrue(app.buttons["podcast-menu"].appears(timeout: 5))
        app.buttons["podcast-menu"].tap()
        XCTAssertTrue(app.buttons["Podcast Settings…"].appears(timeout: 5))
        app.buttons["Podcast Settings…"].tap()

        let all = app.buttons["podcast-download-unplayed"]
        XCTAssertTrue(all.appears(timeout: 5))
        func shows(_ count: String) -> Bool { all.label.contains(count) || (all.value as? String) == count }
        XCTAssertTrue(shows("6"), all.label)
        capture("94-download-unplayed")
        all.tap()
        XCTAssertTrue(app.staticTexts["Download 6 episodes?"].appears(timeout: 5))
        capture("95-download-unplayed-confirm")
        app.buttons["Download"].firstMatch.tap()
        XCTAssertTrue(waitUntil { shows("0") && !all.isEnabled }, all.label)
        app.closeSheet("podcast-settings-close")

        app.tabBars.buttons["Downloads"].tap()
        for n in 4...6 {
            XCTAssertTrue(app.buttons.matching(NSPredicate(format: "label CONTAINS %@", "Episode \(n):")).firstMatch.appears(timeout: 5))
        }
    }

    /// The ⋯ menu unsubscribes, after asking, and goes back to the library without the show.
    func testThePodcastMenuUnsubscribes() {
        let app = open("Slow Cooking")
        let menu = app.buttons["podcast-menu"]
        XCTAssertTrue(menu.appears(timeout: 5))
        menu.tap()
        let unsubscribe = app.buttons["Unsubscribe"]
        XCTAssertTrue(unsubscribe.appears(timeout: 5))
        capture("78-podcast-page-menu")
        unsubscribe.tap()

        let confirm = app.buttons["Unsubscribe"]
        XCTAssertTrue(confirm.appears(timeout: 5), "asks first")
        capture("79-podcast-page-unsubscribe")
        confirm.tap()

        XCTAssertTrue(app.buttons["library-menu"].appears(timeout: 5), "back on the library")
        let row = app.descendants(matching: .any)
            .matching(NSPredicate(format: "label == %@ OR label BEGINSWITH %@", "Slow Cooking", "Slow Cooking,")).firstMatch
        XCTAssertTrue(row.disappears(timeout: 5), "the show is gone")
    }

    func testRandomPastelStaysForTheVisitAndChangesOnReopen() throws {
        let app = open("Night Sky")
        let background = app.descendants(matching: .any)["podcast-pastel"]
        let menu = app.buttons["podcast-menu"]
        XCTAssertTrue(menu.appears(timeout: 5))
        XCTAssertFalse(background.exists)

        func choosePastels(_ choice: String) {
            menu.tap()
            let settings = app.buttons["Podcast Settings…"]
            XCTAssertTrue(settings.appears(timeout: 5))
            settings.tap()
            let picker = app.buttons["podcast-random-pastel"]
            XCTAssertTrue(picker.appears(timeout: 5))
            if !picker.isHittable { app.swipeUp() }
            picker.tap()
            let option = app.buttons[choice].firstMatch
            XCTAssertTrue(option.appears(timeout: 5))
            if choice == "Never" { capture("71-pastel-overrides") }
            option.tap()
            XCTAssertTrue(waitUntil { picker.label.contains(choice) || (picker.value as? String) == choice })
            if choice == "Always" { capture("67-pastel-setting") }
            app.closeSheet("podcast-settings-close")
        }

        choosePastels("Always")
        XCTAssertTrue(background.appears(timeout: 5))
        let first = try XCTUnwrap(background.value as? String)
        capture("68-pastel-show")
        try assertVisiblePastel()
        app.buttons["podcast-summary-toggle"].tap()
        XCTAssertEqual(background.value as? String, first)
        app.tabBars.buttons["Downloads"].tap()
        app.tabBars.buttons["Podcasts"].tap()
        XCTAssertTrue(menu.appears(timeout: 5))
        XCTAssertEqual(background.value as? String, first)

        // Podcast pastels follow the selected appearance independently of the library scene.
        app.navigationBars.buttons.element(boundBy: 0).tap()
        let library = app.buttons["library-menu"]
        XCTAssertTrue(library.appears(timeout: 5))
        library.tap()
        app.buttons["Settings"].tap()
        XCTAssertTrue(app.buttons["settings-appearance"].appears(timeout: 5))
        app.buttons["settings-appearance"].tap()
        let picker = app.buttons["settings-background"]
        XCTAssertTrue(picker.appears(timeout: 5))
        let global = app.switches["settings-random-pastels"]
        XCTAssertTrue(global.appears(timeout: 5))
        XCTAssertEqual(global.value as? String, "0")
        global.coordinate(withNormalizedOffset: CGVector(dx: 0.93, dy: 0.5)).tap()
        XCTAssertTrue(waitUntil { global.value as? String == "1" })
        capture("70-global-pastels")
        app.segmentedControls.buttons["Dark"].tap()
        picker.tap()
        app.buttons["Deep Space"].tap()
        app.closeSettings()
        let row = app.descendants(matching: .any)
            .matching(NSPredicate(format: "label BEGINSWITH 'Night Sky'")).firstMatch
        XCTAssertTrue(row.appears(timeout: 5))
        row.tap()
        XCTAssertTrue(background.appears(timeout: 5))
        let second = try XCTUnwrap(background.value as? String)
        XCTAssertTrue(second.hasSuffix("Dark"))
        XCTAssertNotEqual(first.filter(\.isNumber), second.filter(\.isNumber))
        capture("69-pastel-dark")
        try assertVisiblePastel()
        choosePastels("Never")
        XCTAssertTrue(background.disappears(timeout: 5))
        choosePastels("Default (On)")
        XCTAssertTrue(background.appears(timeout: 5))
        try assertVisiblePastel()
    }

    private func capture(_ name: String) {
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-\(name)"
        attachment.lifetime = .keepAlways
        add(attachment)
    }

    private func open(_ show: String, _ arguments: String...) -> XCUIApplication {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-demoList", "-noAnimations"] + arguments
        app.launch()
        let row = app.descendants(matching: .any)
            .matching(NSPredicate(format: "label == %@ OR label BEGINSWITH %@", show, show + ",")).firstMatch
        XCTAssertTrue(row.appears(timeout: 10))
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
