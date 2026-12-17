import XCTest

/// A reset swaps a freshly seeded library into the running demo, so a test
/// starts clean without paying for a launch.
final class DemoResetUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testAResetStartsFromTheSeededLibraryWithNothingOpen() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()
        let menu = app.buttons["library-menu"]
        XCTAssertTrue(menu.waitForExistence(timeout: 10))
        // Leave a saved setting and an open sheet behind.
        menu.tap()
        app.buttons["View as Grid"].tap()
        XCTAssertTrue(app.buttons["Night Sky"].waitForExistence(timeout: 5))
        menu.tap()
        app.buttons["Settings"].tap()
        XCTAssertTrue(app.navigationBars["Settings"].waitForExistence(timeout: 5))

        app.open(DemoApp.reset)

        XCTAssertTrue(app.navigationBars["Settings"].waitForNonExistence(timeout: 5), "the sheet closed")
        XCTAssertTrue(menu.waitForExistence(timeout: 5))
        menu.tap()
        XCTAssertTrue(app.buttons["View as Grid"].waitForExistence(timeout: 5), "back to the list")
    }
}
