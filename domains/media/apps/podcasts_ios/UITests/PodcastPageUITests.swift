import XCTest

/// A podcast's page opens with the show itself: cover, name, host, and what
/// it's about, a few lines until tapped open.
final class PodcastPageUITests: XCTestCase {
    override func setUp() {
        continueAfterFailure = false
    }

    func testAPodcastPageOpensWithWhatTheShowIsAbout() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()

        let row = app.descendants(matching: .any)
            .matching(NSPredicate(format: "label == %@ OR label BEGINSWITH %@", "Night Sky", "Night Sky,")).firstMatch
        XCTAssertTrue(row.waitForExistence(timeout: 10))
        row.tap()

        let summary = app.descendants(matching: .any)["podcast-summary"]
        XCTAssertTrue(summary.waitForExistence(timeout: 5), "the page says what the show is about")
        let folded = summary.frame.height
        summary.tap()
        XCTAssertTrue(waitUntil { summary.frame.height > folded + 20 }, "a tap shows all of it")

        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-32-podcast-page"
        attachment.lifetime = .keepAlways
        add(attachment)
    }

    private func waitUntil(timeout: TimeInterval = 5, _ condition: () -> Bool) -> Bool {
        let deadline = Date().addingTimeInterval(timeout)
        while !condition() {
            if Date() > deadline { return false }
            RunLoop.current.run(until: Date().addingTimeInterval(0.25))
        }
        return true
    }
}
