import XCTest
@testable import PodcastKit

final class FeedValuesTests: XCTestCase {
    func testDurationAcceptsSecondsAndClockForms() {
        XCTAssertEqual(FeedValues.duration("1218"), 1218)
        XCTAssertEqual(FeedValues.duration("13:28"), 808)
        XCTAssertEqual(FeedValues.duration("01:04:46"), 3886)
        XCTAssertEqual(FeedValues.duration("1:2:3"), 3723)
        XCTAssertEqual(FeedValues.duration(" 277.5 "), 277.5)
    }

    func testDurationRejectsWhatIsNotADuration() {
        XCTAssertNil(FeedValues.duration(""))
        XCTAssertNil(FeedValues.duration("about an hour"))
        XCTAssertNil(FeedValues.duration("1:2:3:4"))
        XCTAssertNil(FeedValues.duration("-30"))
        XCTAssertNil(FeedValues.duration("10:"))
    }

    private func utc(_ y: Int, _ mo: Int, _ d: Int, _ h: Int, _ mi: Int, _ s: Int) -> Date {
        var c = DateComponents()
        (c.year, c.month, c.day, c.hour, c.minute, c.second) = (y, mo, d, h, mi, s)
        var cal = Calendar(identifier: .gregorian)
        cal.timeZone = TimeZone(identifier: "UTC")!
        return cal.date(from: c)!
    }

    func testDateReadsRFC822WithNumericOffsets() {
        XCTAssertEqual(FeedValues.date("Fri, 04 Dec 2026 22:35:02 +0000"), utc(2026, 12, 4, 22, 35, 2))
        XCTAssertEqual(FeedValues.date("Fri, 02 Oct 2026 16:00:00 -0400"), utc(2026, 10, 2, 20, 0, 0))
        XCTAssertEqual(FeedValues.date("Tue, 01 Dec 2026 08:00:00 -0000"), utc(2026, 12, 1, 8, 0, 0))
    }

    func testDateReadsTheLooseFormsFeedsActuallyUse() {
        XCTAssertEqual(FeedValues.date("Tue, 5 Mar 2024 10:00:00 GMT"), utc(2024, 3, 5, 10, 0, 0))
        XCTAssertEqual(FeedValues.date("5 Mar 2024 10:00 PST"), utc(2024, 3, 5, 18, 0, 0))
        XCTAssertEqual(FeedValues.date("Tue, 05 March 2024 10:00:00 EDT"), utc(2024, 3, 5, 14, 0, 0))
        XCTAssertEqual(FeedValues.date("Tue, 05 Mar 24 10:00:00 Z"), utc(2024, 3, 5, 10, 0, 0))
        XCTAssertEqual(FeedValues.date("Tue, 05 Mar 2024 10:00:00"), utc(2024, 3, 5, 10, 0, 0))
        XCTAssertEqual(FeedValues.date("2024-03-05T10:00:00Z"), utc(2024, 3, 5, 10, 0, 0))
        XCTAssertEqual(FeedValues.date("2024-03-05T10:00:00+02:00"), utc(2024, 3, 5, 8, 0, 0))
        XCTAssertEqual(FeedValues.date("2024-03-05T10:00:00"), utc(2024, 3, 5, 10, 0, 0))
        XCTAssertEqual(FeedValues.date("Tue, 05 Mar 2024 10:00:00 +05:30"), utc(2024, 3, 5, 4, 30, 0))
    }

    func testDateRejectsGarbage() {
        XCTAssertNil(FeedValues.date(""))
        XCTAssertNil(FeedValues.date("yesterday"))
        XCTAssertNil(FeedValues.date("Tue, 05 Foo 2024 10:00:00 GMT"))
        XCTAssertNil(FeedValues.date("Tue, 32 Mar 2024 10:00:00 GMT"))
        XCTAssertNil(FeedValues.date("Tue, 05 Mar 2024 25:00:00 GMT"))
        XCTAssertNil(FeedValues.date("Tue, 05 Mar 2024 10:00:00 +5"))
    }
}
