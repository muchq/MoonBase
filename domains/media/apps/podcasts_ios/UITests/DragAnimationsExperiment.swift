import XCTest

/// Temporary (#1837): does `-noAnimations` decide whether a press lifts a
/// folder row? Alternates launches with and without it, one press each,
/// and fails with the tallies so they land in the log.
final class DragAnimationsExperiment: XCTestCase {
    func testFolderDragWithAndWithoutAnimations() {
        var tally = ["noAnimations": [0, 0, 0], "animations": [0, 0, 0]]  // dropped, menu, no lift
        for round in 0..<20 {
            let key = round.isMultiple(of: 2) ? "noAnimations" : "animations"
            tally[key]![outcome(noAnimations: key == "noAnimations")] += 1
        }
        XCTFail("dropped/menu/no-lift: \(tally)")
    }

    private func outcome(noAnimations: Bool) -> Int {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = noAnimations ? ["-demo", "-noAnimations"] : ["-demo"]
        app.launch()
        XCTAssertTrue(text("News", in: app).waitForExistence(timeout: 10))
        text("News", in: app).tap()
        let row = text("World in Ten", in: app), target = text("Morning Brief", in: app)
        XCTAssertTrue(row.waitForExistence(timeout: 5))
        XCTAssertTrue(waitUntil { row.isHittable && target.isHittable })
        row.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.5))
            .press(forDuration: 1.0, thenDragTo: target.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.2)),
                   withVelocity: .slow, thenHoldForDuration: 0.5)
        if waitUntil({ row.frame.minY < target.frame.minY }) { return 0 }
        return app.buttons["Unsubscribe"].exists ? 1 : 2
    }

    private func waitUntil(timeout: TimeInterval = 5, _ condition: () -> Bool) -> Bool {
        let deadline = Date().addingTimeInterval(timeout)
        while !condition() {
            if Date() > deadline { return false }
            RunLoop.current.run(until: Date().addingTimeInterval(0.25))
        }
        return true
    }

    private func text(_ label: String, in app: XCUIApplication) -> XCUIElement {
        app.descendants(matching: .any)
            .matching(NSPredicate(format: "label == %@ OR label BEGINSWITH %@", label, label + ","))
            .firstMatch
    }
}
