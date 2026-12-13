import XCTest

/// Temporary: repeats the folder drag (#1837) to measure how often it drops.
final class FolderDragRepro: XCTestCase {
    static let runs = 20

    func testFolderDragImmediately() { repeatDrag(settle: 0) }
    func testFolderDragAfterSettling() { repeatDrag(settle: 2) }

    func testLibraryDragControl() {
        var failures = 0
        for i in 0..<Self.runs {
            let app = launch()
            XCTAssertTrue(text("Comedy", in: app).waitForExistence(timeout: 10))
            drag(text("Comedy", in: app), onto: text("News", in: app))
            if !ordered(["Comedy", "News", "Tech"], in: app) {
                failures += 1
                shot(900 + i, "library")
            }
            app.terminate()
        }
        XCTAssertEqual(failures, 0, "library drag failed \(failures)/\(Self.runs)")
    }

    private func repeatDrag(settle: TimeInterval) {
        var failures = 0
        for i in 0..<Self.runs {
            let app = launch()
            XCTAssertTrue(text("News", in: app).waitForExistence(timeout: 10))
            text("News", in: app).tap()
            XCTAssertTrue(text("World in Ten", in: app).waitForExistence(timeout: 5))
            if settle > 0 { _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: settle) }
            let before = describe(app)
            drag(text("World in Ten", in: app), onto: text("Morning Brief", in: app))
            if !ordered(["World in Ten", "Morning Brief", "The Long Read"], in: app) {
                failures += 1
                print("REPRO settle=\(settle) run=\(i) before=\(before) after=\(describe(app)) menu=\(app.buttons["Unsubscribe"].exists)")
                shot((settle > 0 ? 960 : 930) + i, settle > 0 ? "folder-settled" : "folder-immediate")
            }
            app.terminate()
        }
        XCTAssertEqual(failures, 0, "folder drag (settle \(settle)s) failed \(failures)/\(Self.runs)")
    }

    private func describe(_ app: XCUIApplication) -> String {
        ["World in Ten", "Morning Brief", "The Long Read", "News"].map {
            let e = text($0, in: app)
            return "\($0)=\(e.elementType.rawValue)@\(e.frame) hit=\(e.isHittable)"
        }.joined(separator: "; ")
    }

    private func ordered(_ labels: [String], in app: XCUIApplication) -> Bool {
        waitUntil { let tops = labels.map { text($0, in: app).frame.minY }; return tops == tops.sorted() }
    }

    private func drag(_ element: XCUIElement, onto target: XCUIElement) {
        XCTAssertTrue(waitUntil { element.isHittable && target.isHittable }, "rows never became hittable")
        let up = target.frame.midY < element.frame.midY
        let to = target.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: up ? 0.2 : 0.8))
        element.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.5))
            .press(forDuration: 1.0, thenDragTo: to, withVelocity: .slow, thenHoldForDuration: 0.5)
    }

    private func waitUntil(timeout: TimeInterval = 5, _ condition: () -> Bool) -> Bool {
        let deadline = Date().addingTimeInterval(timeout)
        while !condition() {
            if Date() > deadline { return false }
            RunLoop.current.run(until: Date().addingTimeInterval(0.25))
        }
        return true
    }

    private func launch() -> XCUIApplication {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = ["-demo", "-noAnimations"]
        app.launch()
        return app
    }

    private func text(_ label: String, in app: XCUIApplication) -> XCUIElement {
        app.descendants(matching: .any)
            .matching(NSPredicate(format: "label == %@ OR label BEGINSWITH %@", label, label + ","))
            .firstMatch
    }

    /// Named so the workflow's export keeps it: one file per failed run.
    private func shot(_ number: Int, _ name: String) {
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "Podcasts-\(number)-\(name)"
        attachment.lifetime = .keepAlways
        add(attachment)
    }
}
