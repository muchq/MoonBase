import XCTest
@testable import WordChains

final class AppVersionTests: XCTestCase {
    func testVersionsCompareByNumber() {
        XCTAssertTrue(AppVersion.isOlder("1.0.9", than: "1.0.16"))
        XCTAssertTrue(AppVersion.isOlder("1.9.9", than: "2.0.0"))
        XCTAssertFalse(AppVersion.isOlder("1.0.16", than: "1.0.9"))
        XCTAssertFalse(AppVersion.isOlder("1.0.16", than: "1.0.16"))
    }

    func testAMissingPartIsZero() {
        XCTAssertFalse(AppVersion.isOlder("1.1", than: "1.1.0"))
        XCTAssertTrue(AppVersion.isOlder("1.1", than: "1.1.1"))
    }

    // Nobody is locked out by a hub without a minimum, or one that sends nonsense.
    func testWhatCannotBeReadIsNotOlder() {
        for minimum in [nil, "", "soon", "9.x", "9..1", "-9", "v9"] as [String?] {
            XCTAssertFalse(AppVersion.isOlder("1.0.16", than: minimum), minimum ?? "nil")
        }
        XCTAssertFalse(AppVersion.isOlder(nil, than: "9.0.0"))
    }
}
