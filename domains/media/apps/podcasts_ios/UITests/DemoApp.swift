import XCTest

/// The demo app, shared across tests. A launch costs about 10 s (automation
/// session, idle, terminating the last process); a reset swaps in a freshly
/// seeded model in the running one. Other arguments relaunch.
enum DemoApp {
    static let reset = URL(string: "tippycasts-demo://reset")!
    static let arguments = ["-demo", "-noAnimations"]
    /// XCTest runs one test at a time.
    nonisolated(unsafe) private static var running: (app: XCUIApplication, extra: [String])?

    static func launch(_ extra: [String] = []) -> XCUIApplication {
        if let running, running.extra == extra, running.app.state == .runningForeground {
            running.app.open(reset)
            return running.app
        }
        let app = XCUIApplication(bundleIdentifier: "com.muchq.podcasts")
        app.launchArguments = arguments + extra
        app.launch()
        running = (app, extra)
        return app
    }
}
