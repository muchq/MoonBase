import XCTest

extension XCUIApplication {
    /// Settings closes from the top left of its first screen; a sub-screen
    /// goes back there first.
    func closeSettings(file: StaticString = #filePath, line: UInt = #line) {
        let close = buttons["settings-close"]
        for _ in 0..<3 where !close.exists {
            navigationBars.buttons.element(boundBy: 0).tap()
            _ = close.waitForExistence(timeout: 3)
        }
        XCTAssertTrue(close.isHittable, "Settings has no close button", file: file, line: line)
        close.tap()
        XCTAssertTrue(close.waitForNonExistence(timeout: 5), "Settings didn't close", file: file, line: line)
    }
}
