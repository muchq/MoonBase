import XCTest

extension XCUIApplication {
    /// Settings closes from the top left of its first screen; a sub-screen
    /// goes back there first.
    func closeSettings(file: StaticString = #filePath, line: UInt = #line) {
        let close = buttons["settings-close"]
        // Sub-screens are one level deep; tap waits out the pop.
        if !close.exists { navigationBars.buttons.element(boundBy: 0).tap() }
        close.tap()
        XCTAssertTrue(close.waitForNonExistence(timeout: 5), "Settings didn't close", file: file, line: line)
    }
}
