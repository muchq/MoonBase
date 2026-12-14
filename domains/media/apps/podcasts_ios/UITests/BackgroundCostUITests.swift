import XCTest

/// The CPU time each background costs the app over 5 s on the library, in the
/// simulator. The workflow prints the numbers; they are reported, not gated.
/// A device's energy number needs Instruments on hardware.
final class BackgroundCostUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testCostWithNoBackground() { cost(of: "None") }
    func testCostOfFractals() { cost(of: "Fractals") }
    func testCostOfLandscape() { cost(of: "Landscape") }
    func testCostOfDeepSpace() { cost(of: "Deep Space") }

    private func cost(of name: String) {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()
        XCTAssertTrue(app.buttons["library-menu"].waitForExistence(timeout: 10))
        app.buttons["library-menu"].tap()
        XCTAssertTrue(app.buttons["Settings"].waitForExistence(timeout: 5))
        app.buttons["Settings"].tap()
        let picker = app.buttons["settings-background"]
        XCTAssertTrue(picker.waitForExistence(timeout: 5))
        picker.tap()
        XCTAssertTrue(app.buttons[name].waitForExistence(timeout: 5))
        app.buttons[name].tap()
        app.buttons["Done"].tap()
        XCTAssertTrue(app.buttons["library-menu"].waitForExistence(timeout: 5))
        let options = XCTMeasureOptions()
        options.iterationCount = 3
        measure(metrics: [XCTCPUMetric(application: app)], options: options) {
            _ = XCTWaiter.wait(for: [XCTestExpectation(description: "on the library")], timeout: 5)
        }
    }
}
