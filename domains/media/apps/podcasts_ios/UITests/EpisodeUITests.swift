import XCTest

/// Tapping an episode opens its sheet; the row's own button plays. How the
/// show notes render is in ShowNotesTests.
final class EpisodeUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testTappingAnEpisodeOpensItsDetailsWithoutPlaying() {
        let app = openNightSky()

        row("Episode 6", in: app).tap()
        let sheet = app.descendants(matching: .any)["episode-sheet"]
        XCTAssertTrue(sheet.waitForExistence(timeout: 5))
        XCTAssertTrue(containing("What we got wrong last time", in: app).exists, "show notes")
        XCTAssertTrue(app.links["demo.invalid/notes"].exists, "a link in the notes stays a link")
        XCTAssertTrue(sheet.buttons["Download"].exists)
        XCTAssertTrue(sheet.buttons["Mark Played"].exists)
        XCTAssertTrue(sheet.buttons["Transcript"].exists)
        XCTAssertTrue(sheet.buttons["Play"].exists, "opening an episode doesn't play it")
        capture("15-episode")

        sheet.buttons["Mark Played"].tap()
        XCTAssertTrue(sheet.buttons["Mark Unplayed"].waitForExistence(timeout: 5))
        sheet.buttons["Mark Unplayed"].tap()

        sheet.buttons["Play"].tap()
        XCTAssertTrue(sheet.buttons["Pause"].waitForExistence(timeout: 5), "the sheet's button follows the player")
        sheet.buttons["Pause"].tap()
    }

    func testTheRowsPlayButtonPlaysWithoutOpeningTheSheet() {
        let app = openNightSky()

        let play = app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode 6")).firstMatch
        XCTAssertTrue(play.waitForExistence(timeout: 5))
        play.tap()
        let playing = app.staticTexts["mini-player-title"]
        XCTAssertTrue(playing.waitForExistence(timeout: 5))
        XCTAssertTrue(playing.label.hasPrefix("Episode 6"), playing.label)
        XCTAssertFalse(app.descendants(matching: .any)["episode-sheet"].exists)
        app.buttons["Pause"].firstMatch.tap()
    }

    /// The play button sits at the row's trailing edge and the open target
    /// reaches it, so no part of a short-titled row is dead.
    func testTheWholeRowUpToThePlayButtonOpensTheEpisode() {
        let app = openNightSky()

        let open = row("Episode 6", in: app)
        let play = app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", "Play Episode 6")).firstMatch
        XCTAssertTrue(play.waitForExistence(timeout: 5))
        let edge = app.windows.firstMatch.frame.maxX
        XCTAssertGreaterThan(play.frame.maxX, edge - 40, "play: \(play.frame) window edge: \(edge)")
        XCTAssertGreaterThanOrEqual(open.frame.maxX, play.frame.minX - 16, "open: \(open.frame) play: \(play.frame)")
    }

    /// In Downloads a row moves or goes as its download changes; the sheet
    /// stays put while it does.
    func testRemovingADownloadFromDownloadsKeepsTheSheetOpen() {
        let app = openNightSky()

        row("Episode 6", in: app).tap()
        let sheet = app.descendants(matching: .any)["episode-sheet"]
        XCTAssertTrue(sheet.waitForExistence(timeout: 5))
        sheet.buttons["Download"].tap()
        XCTAssertTrue(sheet.buttons["Remove Download"].waitForExistence(timeout: 5))
        app.buttons["Done"].tap()
        XCTAssertTrue(sheet.waitForNonExistence(timeout: 5))

        app.navigationBars.buttons.element(boundBy: 0).tap()
        app.buttons["library-menu"].tap()
        app.buttons["Downloads"].tap()
        // demo.invalid never resolves, so it waits in Downloading.
        XCTAssertTrue(row("Episode 6", in: app).waitForExistence(timeout: 5))
        row("Episode 6", in: app).tap()
        XCTAssertTrue(sheet.waitForExistence(timeout: 5))
        sheet.buttons["Remove Download"].tap()
        XCTAssertTrue(sheet.buttons["Download"].waitForExistence(timeout: 5), "the sheet outlives its row")
        XCTAssertFalse(row("Episode 6", in: app).exists, "the row is gone from Downloads")
    }

    private func row(_ title: String, in app: XCUIApplication) -> XCUIElement {
        app.buttons.matching(identifier: "episode-row").matching(NSPredicate(format: "label CONTAINS %@", title)).firstMatch
    }

    private func openNightSky() -> XCUIApplication {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()
        XCTAssertTrue(containing("Night Sky", in: app).waitForExistence(timeout: 10))
        containing("Night Sky", in: app).tap()
        XCTAssertTrue(containing("Episode 6", in: app).waitForExistence(timeout: 5))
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
