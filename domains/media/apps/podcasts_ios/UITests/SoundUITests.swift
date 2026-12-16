import XCTest

/// The Sound tab: a level per color of noise, and play.
final class SoundUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testTheSoundTabPlaysAMix() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()
        let tab = app.tabBars.buttons["Sound"]
        XCTAssertTrue(tab.waitForExistence(timeout: 10))
        tab.tap()

        let play = app.buttons["sound-play"]
        XCTAssertTrue(play.waitForExistence(timeout: 5))
        XCTAssertFalse(play.isEnabled, "a silent mix has nothing to play")
        app.sliders["sound-level-pink"].adjust(toNormalizedSliderPosition: 0.6)
        app.sliders["sound-level-brown"].adjust(toNormalizedSliderPosition: 0.3)
        XCTAssertTrue(play.isEnabled)
        play.tap()
        XCTAssertEqual(play.label, "Stop")
        capture("36-sound")
        play.tap()
        XCTAssertEqual(play.label, "Play")
    }

    private func capture(_ screen: String) {
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-\(screen)"
        attachment.lifetime = .keepAlways
        add(attachment)
    }
}
