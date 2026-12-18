import Foundation
import PodcastKit
import XCTest

/// The Steps tab's chart: bars oldest first, a rounded average, an axis
/// that ends on a round number, and a selected day.
final class StepWeekTests: XCTestCase {
    private let calendar: Calendar = {
        var calendar = Calendar(identifier: .gregorian)
        calendar.timeZone = TimeZone(identifier: "UTC")!
        return calendar
    }()
    private let now = Date(timeIntervalSince1970: 1_797_435_000) // 2026-12-16 15:30 UTC

    /// Newest first, as `StepsReport` gives them.
    private func week(_ steps: [Int]) -> StepWeek {
        let days = zip(StepDays.lastWeek(until: now, calendar: calendar), steps).map {
            StepDay(interval: $0, count: StepCount(steps: $1, meters: nil))
        }
        return StepWeek(days: days)
    }

    func testBarsRunOldestToToday() {
        let w = week([7, 6, 5, 4, 3, 2, 1])
        XCTAssertEqual(w.bars.map(\.count.steps), [1, 2, 3, 4, 5, 6, 7])
        XCTAssertEqual(w.today.count.steps, 7)
    }

    func testTheAverageIsOverSevenDaysRounded() {
        XCTAssertEqual(week([1, 1, 1, 1, 1, 1, 0]).average, 1, "6/7 rounds up")
        XCTAssertEqual(week([3, 0, 0, 0, 0, 0, 0]).average, 0, "3/7 rounds down")
        XCTAssertEqual(week([4, 0, 0, 0, 0, 0, 0]).average, 1, "4/7 rounds up")
        XCTAssertEqual(week([8000, 8000, 8000, 8000, 8000, 8000, 4212]).average, 7459)
    }

    func testTheAxisEndsOnARoundStep() {
        XCTAssertEqual(StepAxis(fitting: 13_400), StepAxis(top: 15_000, step: 5_000))
        XCTAssertEqual(StepAxis(fitting: 8_000), StepAxis(top: 8_000, step: 2_000))
        XCTAssertEqual(StepAxis(fitting: 8_001), StepAxis(top: 10_000, step: 5_000))
        XCTAssertEqual(StepAxis(fitting: 4_212), StepAxis(top: 6_000, step: 2_000))
        XCTAssertEqual(StepAxis(fitting: 42_000), StepAxis(top: 60_000, step: 20_000))
    }

    func testAWeekWithoutStepsStillHasAnAxis() {
        XCTAssertEqual(StepAxis(fitting: 0), StepAxis(top: 1_000, step: 500))
    }

    func testTheTargetIsTenThousandSteps() {
        XCTAssertEqual(StepWeek.target, 10_000)
    }

    /// The target line is always on the chart, however quiet the week.
    func testTheAxisReachesTheTarget() {
        XCTAssertEqual(week([0, 0, 0, 0, 0, 0, 0]).axis, StepAxis(top: 10_000, step: 5_000))
        XCTAssertEqual(week([4_212, 5_000, 6_000, 0, 0, 0, 0]).axis.top, 10_000)
    }

    func testTheAxisFitsABusierDayThanTheTarget() {
        XCTAssertEqual(week([100, 13_400, 9_000, 0, 0, 0, 0]).axis.top, 15_000)
    }

    func testTodayIsSelectedUntilAnotherDayIs() {
        let w = week([7, 6, 5, 4, 3, 2, 1])
        XCTAssertEqual(w.day(at: nil), w.today)
    }

    /// Where a tap or drag lands on the chart: any time within a day picks
    /// it; beyond either end, the nearest day.
    func testAnyTimeWithinADayPicksIt() {
        let w = week([7, 6, 5, 4, 3, 2, 1])
        let oldest = w.bars[0]
        XCTAssertEqual(w.day(at: oldest.interval.start.addingTimeInterval(3600 * 20)), oldest)
        XCTAssertEqual(w.day(at: w.bars[3].interval.start), w.bars[3])
        XCTAssertEqual(w.day(at: oldest.interval.start.addingTimeInterval(-86_400 * 3)), oldest)
        XCTAssertEqual(w.day(at: now.addingTimeInterval(86_400 * 3)), w.today)
    }
}
