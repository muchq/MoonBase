import XCTest

/// Settings' "Transcribe downloads", end to end. `-demoDownloads` lands a
/// download at once without the network, and transcribes with a stand-in
/// for the speech model. Which downloads qualify, and the queue, are in
/// PodcastKitTests.
final class AutoTranscribeUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testADownloadIsTranscribedAndFoundBySearch() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations", "-demoDownloads"]
        app.launch()

        XCTAssertTrue(app.buttons["library-menu"].waitForExistence(timeout: 10))
        app.buttons["library-menu"].tap()
        app.buttons["Settings"].tap()
        let toggle = app.switches["settings-auto-transcribe"]
        XCTAssertTrue(toggle.waitForExistence(timeout: 5))
        for _ in 0..<6 where !toggle.isHittable { app.swipeUp() }
        XCTAssertEqual(toggle.value as? String, "0", "off by default")
        // The switch sits at the row's trailing edge; the label doesn't toggle it.
        toggle.coordinate(withNormalizedOffset: CGVector(dx: 0.93, dy: 0.5)).tap()
        XCTAssertEqual(toggle.value as? String, "1")
        capture("73-auto-transcribe-setting")
        app.buttons["Done"].tap()

        let show = containing("Night Sky", in: app)
        XCTAssertTrue(show.waitForExistence(timeout: 5))
        show.tap()
        let row = app.buttons.matching(NSPredicate(format: "identifier == 'episode-row' AND label CONTAINS 'Episode 5'")).firstMatch
        XCTAssertTrue(row.waitForExistence(timeout: 5))
        row.swipeLeft()
        XCTAssertTrue(app.buttons["Download"].waitForExistence(timeout: 5))
        app.buttons["Download"].tap()

        app.buttons["podcast-menu"].tap()
        app.buttons["Search Transcripts"].tap()
        let field = app.searchFields["Words from Night Sky"]
        XCTAssertTrue(field.waitForExistence(timeout: 5))
        field.tap()
        field.typeText("dictated")
        let found = app.buttons.matching(NSPredicate(format: "identifier == 'transcript-episode' AND label CONTAINS 'Episode 5'")).firstMatch
        // The search runs as you type, so type again until the transcript lands.
        for _ in 0..<10 where !found.waitForExistence(timeout: 2) {
            field.typeText(" ")
            field.typeText(XCUIKeyboardKey.delete.rawValue)
        }
        XCTAssertTrue(found.exists, "the new download's transcript is searchable")
        capture("74-auto-transcribed-search")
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
