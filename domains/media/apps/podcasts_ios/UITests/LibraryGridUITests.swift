import XCTest

/// The library and its folders as cover art. Which podcasts a folder tile
/// shows is in PodcastKitTests.
final class LibraryGridUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    func testTheGridShowsFoldersAndPodcastsAndOpensThem() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()

        XCTAssertTrue(app.buttons["library-menu"].waitForExistence(timeout: 10))
        app.buttons["library-menu"].tap()
        app.buttons["View as Grid"].tap()
        XCTAssertTrue(app.buttons["Night Sky"].waitForExistence(timeout: 5), "podcasts are tiles")
        capture("13-grid")

        app.buttons["News, folder, 3 podcasts"].tap()
        XCTAssertTrue(app.navigationBars["News"].waitForExistence(timeout: 5))
        XCTAssertTrue(app.buttons["Morning Brief"].waitForExistence(timeout: 5), "a folder keeps the grid")
        capture("14-folder-grid")
    }

    private func capture(_ screen: String) {
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-\(screen)"
        attachment.lifetime = .keepAlways
        add(attachment)
    }
}
