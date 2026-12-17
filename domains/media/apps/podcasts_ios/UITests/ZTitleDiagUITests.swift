import XCTest

/// Temporary: what iOS 26 puts in the library's navigation bar.
final class ZTitleDiagUITests: XCTestCase {
    func testDumpBar() {
        for extra in [[], ["-demoRefresh"]] {
            let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
            app.launchArguments = ["-demo", "-noAnimations"] + extra
            app.launch()
            _ = app.buttons["library-menu"].waitForExistence(timeout: 10)
            sleep(2)
            print("=== BAR DUMP \(extra)")
            print(app.navigationBars.firstMatch.debugDescription)
            let titles = app.descendants(matching: .any).matching(identifier: "library-title")
            for i in 0..<titles.count {
                let e = titles.element(boundBy: i)
                print("library-title[\(i)] type=\(e.elementType.rawValue) frame=\(e.frame) hittable=\(e.isHittable) label=\(e.label)")
            }
            let shot = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
            shot.name = "Podcasts-90-diag\(extra.isEmpty ? "" : "-refresh")"
            shot.lifetime = .keepAlways
            add(shot)
            app.terminate()
        }
    }
}
