import XCTest

extension XCTestCase {
    /// Has the app log its redraws, attached as "redraws" if this test fails.
    /// Call before launching.
    func logRedraws(of app: XCUIApplication) {
        let log = NSTemporaryDirectory() + "redraws-\(UUID().uuidString).txt"
        FileManager.default.createFile(atPath: log, contents: nil)
        app.launchEnvironment["REDRAW_LOG"] = log
        addTeardownBlock {
            let redraws = (try? String(contentsOfFile: log, encoding: .utf8)) ?? ""
            let attachment = XCTAttachment(string: redraws)
            attachment.name = "redraws"
            self.add(attachment)
            // A log that stopped working would go unnoticed until it was needed.
            XCTAssertTrue(redraws.contains("library-menu"), "the app logged no redraws")
        }
    }
}
