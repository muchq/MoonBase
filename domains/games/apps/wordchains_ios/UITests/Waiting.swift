import XCTest

extension XCUIElement {
    /// `waitForExistence` first checks a second in, even for an element
    /// already on screen; this returns at once for one that is.
    func appears(timeout: TimeInterval) -> Bool { exists || waitForExistence(timeout: timeout) }

    /// Likewise for one already gone.
    func disappears(timeout: TimeInterval) -> Bool { !exists || waitForNonExistence(timeout: timeout) }
}
