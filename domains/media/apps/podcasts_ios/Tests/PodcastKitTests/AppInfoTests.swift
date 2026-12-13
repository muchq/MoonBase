import XCTest
@testable import PodcastKit

final class AppInfoTests: XCTestCase {
    func testVersionAndBuild() {
        XCTAssertEqual(AppInfo.version(["CFBundleShortVersionString": "0.1.4", "CFBundleVersion": "7"]), "Version 0.1.4 (7)")
    }

    func testAMissingKeyIsAQuestionMark() {
        XCTAssertEqual(AppInfo.version([:]), "Version ? (?)")
        XCTAssertEqual(AppInfo.version(["CFBundleShortVersionString": "1.0"]), "Version 1.0 (?)")
    }
}
