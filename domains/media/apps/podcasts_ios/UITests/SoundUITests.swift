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
        let level = app.sliders["sound-level-pink"].value as? String
        XCTAssertNotNil(level)
        app.tabBars.buttons["Podcasts"].tap()
        tab.tap()
        XCTAssertTrue(play.waitForExistence(timeout: 5))
        XCTAssertEqual(play.label, "Stop")
        XCTAssertEqual(app.sliders["sound-level-pink"].value as? String, level)
        capture("36-sound")
        play.tap()
        XCTAssertEqual(play.label, "Play")
    }

    /// A timer counts down from what's picked; Stop ends it.
    func testTheTimerCountsDownAndStopEndsIt() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()
        let tab = app.tabBars.buttons["Sound"]
        XCTAssertTrue(tab.waitForExistence(timeout: 10))
        tab.tap()
        let timer = app.buttons["sound-timer"]
        XCTAssertTrue(timer.waitForExistence(timeout: 5))
        XCTAssertTrue(shown(timer).contains("Off"), shown(timer))

        app.sliders["sound-level-pink"].adjust(toNormalizedSliderPosition: 0.6)
        app.buttons["sound-play"].tap()
        timer.tap()
        XCTAssertTrue(app.buttons["15 Minutes"].waitForExistence(timeout: 5))
        app.buttons["15 Minutes"].tap()
        XCTAssertNotNil(shown(timer).range(of: #"1[45]:\d\d"#, options: .regularExpression), shown(timer))
        capture("37-sound-timer")

        app.buttons["sound-play"].tap()
        XCTAssertTrue(shown(timer).contains("Off"), "stopped by hand: \(shown(timer))")
    }

    func testQueueMixAndPauseIt() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()
        let tab = app.tabBars.buttons["Sound"]
        XCTAssertTrue(tab.waitForExistence(timeout: 10))
        tab.tap()
        let pink = app.sliders["sound-level-pink"]
        XCTAssertTrue(pink.waitForExistence(timeout: 5))
        pink.adjust(toNormalizedSliderPosition: 0.6)
        let last = app.buttons["sound-last"]
        if !last.isHittable { app.swipeUp() }
        XCTAssertTrue(last.waitForExistence(timeout: 5))
        capture("59-queue-sound")
        last.tap()
        app.tabBars.buttons["Up Next"].tap()
        let row = app.buttons["up-next-row"].firstMatch
        XCTAssertTrue(row.waitForExistence(timeout: 5))
        XCTAssertTrue(row.label.contains("Pink Noise"))
        XCTAssertTrue(row.label.contains("15:00"), "picker minutes become a TimedMix duration")
        row.tap()
        let toggle = app.buttons["queued-sound-toggle"]
        XCTAssertTrue(toggle.waitForExistence(timeout: 5))
        XCTAssertEqual(toggle.label, "Pause Mix")
        capture("60-playing-mix")
        toggle.tap()
        XCTAssertTrue(toggle.wait(for: \.label, toEqual: "Resume Mix", timeout: 5))
        app.buttons["queued-sound-next"].tap()
        XCTAssertTrue(toggle.waitForNonExistence(timeout: 5))
    }

    private func shown(_ element: XCUIElement) -> String {
        "\(element.label) \(element.value as? String ?? "")"
    }

    private func capture(_ screen: String) {
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-\(screen)"
        attachment.lifetime = .keepAlways
        add(attachment)
    }
}
