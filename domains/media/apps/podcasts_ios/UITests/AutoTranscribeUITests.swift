import XCTest

/// Settings' "Transcribe downloads", end to end. `-demoDownloads` lands a
/// download at once without the network, and transcribes with a stand-in
/// for the speech model. Which downloads qualify, and the queue, are in
/// PodcastKitTests.
final class AutoTranscribeUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    /// Episode 5 lands before the setting is on, so turning it on catches it
    /// up; Episode 4 lands after, so finishing queues it. The launch path,
    /// which catches up downloads that landed while the app was closed, is
    /// covered in PodcastKitTests only.
    func testDownloadsAreTranscribedAndFoundBySearch() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations", "-demoDownloads"]
        app.launch()

        let show = containing("Night Sky", in: app)
        XCTAssertTrue(show.waitForExistence(timeout: 10))
        show.tap()
        download("Episode 5", in: app)
        app.navigationBars.buttons["TippyCasts"].tap()

        XCTAssertTrue(app.buttons["library-menu"].waitForExistence(timeout: 5))
        app.buttons["library-menu"].tap()
        app.buttons["Settings"].tap()
        XCTAssertTrue(app.buttons["settings-downloads"].waitForExistence(timeout: 5))
        app.buttons["settings-downloads"].tap()
        let toggle = app.switches["settings-auto-transcribe"]
        XCTAssertTrue(toggle.waitForExistence(timeout: 5))
        for _ in 0..<6 where !toggle.isHittable { app.swipeUp() }
        XCTAssertEqual(toggle.value as? String, "0", "off by default")
        // The switch sits at the row's trailing edge; the label doesn't toggle it.
        toggle.coordinate(withNormalizedOffset: CGVector(dx: 0.93, dy: 0.5)).tap()
        XCTAssertEqual(toggle.value as? String, "1")
        capture("73-auto-transcribe-setting")
        app.buttons["Done"].tap()

        XCTAssertTrue(show.waitForExistence(timeout: 5))
        show.tap()
        download("Episode 4", in: app)

        app.buttons["podcast-menu"].tap()
        app.buttons["Search Transcripts"].tap()
        let field = app.searchFields["Words from Night Sky"]
        XCTAssertTrue(field.waitForExistence(timeout: 5))
        field.tap()
        field.typeText("dictated")
        let found = ["Episode 5", "Episode 4"].map { episode in
            app.buttons.matching(NSPredicate(format: "identifier == 'transcript-episode' AND label CONTAINS %@", episode)).firstMatch
        }
        // The search runs as you type, so type again until both transcripts land.
        for _ in 0..<15 where !found.allSatisfy({ $0.waitForExistence(timeout: 2) }) {
            field.typeText(" ")
            field.typeText(XCUIKeyboardKey.delete.rawValue)
        }
        XCTAssertTrue(found[0].exists, "a download from before the setting was turned on")
        XCTAssertTrue(found[1].exists, "a download after")
        capture("74-auto-transcribed-search")
    }

    private func download(_ episode: String, in app: XCUIApplication) {
        let row = app.buttons.matching(NSPredicate(format: "identifier == 'episode-row' AND label CONTAINS %@", episode)).firstMatch
        XCTAssertTrue(row.waitForExistence(timeout: 5))
        row.swipeLeft()
        XCTAssertTrue(app.buttons["Download"].waitForExistence(timeout: 5))
        app.buttons["Download"].tap()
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
