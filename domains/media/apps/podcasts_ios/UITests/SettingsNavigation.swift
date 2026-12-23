import XCTest

extension XCUIApplication {
    /// Settings closes from the top left of its first screen; a sub-screen
    /// goes back there first.
    func closeSettings(file: StaticString = #filePath, line: UInt = #line) {
        let close = buttons["settings-close"]
        // Sub-screens are one level deep; tap waits out the pop.
        if !close.exists { navigationBars.buttons.element(boundBy: 0).tap() }
        close.tap()
        XCTAssertTrue(close.disappears(timeout: 5), "Settings didn't close", file: file, line: line)
    }

    /// Closes a sheet from its back button, which sits at the top left with no Done beside it.
    func closeSheet(_ id: String, file: StaticString = #filePath, line: UInt = #line) {
        let close = buttons[id]
        XCTAssertTrue(close.appears(timeout: 5), "no \(id)", file: file, line: line)
        XCTAssertLessThan(close.frame.midX, windows.firstMatch.frame.midX, "\(id) at \(close.frame)", file: file, line: line)
        close.tap()
        XCTAssertTrue(close.disappears(timeout: 5), "\(id) didn't close", file: file, line: line)
    }
}
