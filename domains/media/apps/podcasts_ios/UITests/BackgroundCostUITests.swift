import XCTest

/// The CPU time each background costs the app process over 5 s on the
/// library, in the simulator. Compositing (the scrim, any blur) happens in the
/// render server and isn't counted. Only a "measure" dispatch of the podcasts
/// workflow runs these and prints the numbers; nothing gates on
/// them. A device's energy number needs Instruments on hardware.
final class BackgroundCostUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testCostWithNoBackground() { cost(of: "None", kind: "none") }
    func testCostOfFractals() { cost(of: "Fractals", kind: "fractal") }
    func testCostOfLightLandscape() { cost(of: "Landscape", kind: "landscape", mode: "Light") }
    func testCostOfLandscape() { cost(of: "Landscape", kind: "landscape") }
    func testCostOfDeepSpace() { cost(of: "Deep Space", kind: "space") }

    private func cost(of name: String, kind: String, mode: String = "Dark") {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-demoList", "-noAnimations"]
        app.launch()
        XCTAssertTrue(app.buttons["library-menu"].appears(timeout: 10))
        app.buttons["library-menu"].tap()
        XCTAssertTrue(app.buttons["Settings"].appears(timeout: 5))
        app.buttons["Settings"].tap()
        XCTAssertTrue(app.buttons["settings-appearance"].appears(timeout: 5))
        app.buttons["settings-appearance"].tap()
        app.segmentedControls.buttons[mode].tap()
        let picker = app.buttons["settings-background"]
        XCTAssertTrue(picker.appears(timeout: 5))
        picker.tap()
        XCTAssertTrue(app.buttons[name].appears(timeout: 5))
        app.buttons[name].tap()
        app.closeSettings()
        // Chosen and running, not held still: otherwise the number measures nothing.
        let background = app.descendants(matching: .any)["library-background"]
        wait(for: [expectation(for: NSPredicate(format: "value == %@", kind), evaluatedWith: background)], timeout: 5)
        let options = XCTMeasureOptions()
        options.iterationCount = 3
        measure(metrics: [XCTCPUMetric(application: app)], options: options) {
            _ = XCTWaiter.wait(for: [XCTestExpectation(description: "on the library")], timeout: 5)
        }
    }
}
