import XCTest
@testable import WordChains

final class ChangelogTests: XCTestCase {
    func testNewestFirstOneEntryPerVersionBackTo1_0_0() {
        let versions = Changelog.releases.map { $0.version.split(separator: ".").map { Int($0)! } }
        for (newer, older) in zip(versions, versions.dropFirst()) {
            XCTAssertTrue(older.lexicographicallyPrecedes(newer), "\(older) listed before \(newer)")
        }
        XCTAssertEqual(versions.last, [1, 0, 0])
    }

    func testEveryReleaseSaysWhatChanged() {
        for release in Changelog.releases {
            XCTAssertFalse(release.notes.isEmpty, release.version)
            XCTAssertFalse(release.notes.contains { $0.isEmpty }, release.version)
        }
    }
}
