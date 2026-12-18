import Foundation
import PodcastKit
import XCTest

/// The Steps tab's week: today so far, then the six whole days before it.
final class StepDaysTests: XCTestCase {
    private func calendar(_ zone: String) -> Calendar {
        var calendar = Calendar(identifier: .gregorian)
        calendar.timeZone = TimeZone(identifier: zone)!
        return calendar
    }

    private func date(_ text: String, in calendar: Calendar) -> Date {
        let formatter = DateFormatter()
        formatter.calendar = calendar
        formatter.timeZone = calendar.timeZone
        formatter.locale = Locale(identifier: "en_US_POSIX")
        formatter.dateFormat = "yyyy-MM-dd HH:mm"
        return formatter.date(from: text)!
    }

    func testTodaySoFarThenSixWholeDaysNewestFirst() {
        let cal = calendar("UTC")
        let now = date("2026-12-16 15:30", in: cal)
        let days = StepDays.lastWeek(until: now, calendar: cal)
        XCTAssertEqual(days.count, 7)
        XCTAssertEqual(days[0], DateInterval(start: date("2026-12-16 00:00", in: cal), end: now))
        XCTAssertEqual(days[1], DateInterval(start: date("2026-12-15 00:00", in: cal), end: date("2026-12-16 00:00", in: cal)))
        XCTAssertEqual(days[6].start, date("2026-12-10 00:00", in: cal))
        for (later, earlier) in zip(days, days.dropFirst()) { XCTAssertEqual(earlier.end, later.start, "no gaps") }
    }

    /// Midnight to midnight, not 24 hours: the day the clocks go forward is 23.
    func testADaylightSavingDayIsMidnightToMidnight() {
        let cal = calendar("America/New_York")
        let days = StepDays.lastWeek(until: date("2026-03-09 10:00", in: cal), calendar: cal)
        XCTAssertEqual(days[1].start, date("2026-03-08 00:00", in: cal))
        XCTAssertEqual(days[1].duration, 23 * 3600)
    }

    func testJustAfterMidnightTodayIsShort() {
        let cal = calendar("UTC")
        let now = date("2026-12-16 00:01", in: cal)
        XCTAssertEqual(StepDays.lastWeek(until: now, calendar: cal)[0].duration, 60)
    }

    private struct FakePedometer: Pedometer {
        var isAvailable = true
        var isDenied = false
        var failing: Error?
        var failingDay: Date?
        var steps: @Sendable (DateInterval) -> Int = { _ in 1000 }
        /// Today's running count as Core Motion would push it.
        var live: [Int] = []
        var liveStarts: Recorder?

        func count(_ interval: DateInterval) async throws -> StepCount {
            if let failing { throw failing }
            if interval.start == failingDay { throw PedometerError.other }
            return StepCount(steps: steps(interval), meters: Double(steps(interval)) * 0.7)
        }

        func updates(from start: Date) -> AsyncStream<StepCount> {
            liveStarts?.record(start)
            return AsyncStream { continuation in
                for steps in live { continuation.yield(StepCount(steps: steps, meters: nil)) }
                continuation.finish()
            }
        }
    }

    final class Recorder: @unchecked Sendable {
        private let lock = NSLock()
        private var dates: [Date] = []
        func record(_ date: Date) { lock.withLock { dates.append(date) } }
        var recorded: [Date] { lock.withLock { dates } }
    }

    private func reports(_ pedometer: FakePedometer, until now: Date, calendar: Calendar) async -> [StepsReport] {
        var all: [StepsReport] = []
        for await report in StepsReport.live(from: pedometer, until: now, calendar: calendar) { all.append(report) }
        return all
    }

    /// The week is counted once; after that only today's bar moves, as
    /// Core Motion reports steps, counted from today's midnight.
    func testTheWeekIsCountedOnceThenTodayFollowsTheLiveCount() async {
        let cal = calendar("UTC")
        let now = date("2026-12-16 15:30", in: cal)
        let starts = Recorder()
        let pedometer = FakePedometer(steps: { _ in 1000 }, live: [1200, 1350], liveStarts: starts)
        let all = await reports(pedometer, until: now, calendar: cal)
        XCTAssertEqual(all.count, 3)
        guard case .week(let first) = all[0], case .week(let last) = all[2] else { return XCTFail("no week") }
        XCTAssertEqual(first.map(\.count.steps), Array(repeating: 1000, count: 7))
        XCTAssertEqual(last.map(\.count.steps), [1350] + Array(repeating: 1000, count: 6))
        XCTAssertEqual(last.map(\.interval), first.map(\.interval))
        XCTAssertEqual(starts.recorded, [date("2026-12-16 00:00", in: cal)])
    }

    func testNoLiveCountWithoutAWeek() async {
        let starts = Recorder()
        let all = await reports(FakePedometer(isDenied: true, live: [5], liveStarts: starts), until: .now, calendar: calendar("UTC"))
        XCTAssertEqual(all, [.denied])
        XCTAssertEqual(starts.recorded, [], "never asks Core Motion for updates")
    }

    func testNoStepCountingSaysSo() async {
        let report = await StepsReport.make(from: FakePedometer(isAvailable: false), until: .now, calendar: calendar("UTC"))
        XCTAssertEqual(report, .unavailable)
    }

    func testMotionAndFitnessSwitchedOffSaysSo() async {
        let report = await StepsReport.make(from: FakePedometer(isDenied: true), until: .now, calendar: calendar("UTC"))
        XCTAssertEqual(report, .denied)
    }

    /// The first query is what asks; a no there arrives as an error.
    func testANoToTheFirstAskSaysSo() async {
        let report = await StepsReport.make(from: FakePedometer(failing: PedometerError.notAuthorized),
                                            until: .now, calendar: calendar("UTC"))
        XCTAssertEqual(report, .denied)
    }

    func testTheWeekCountsEachDayNewestFirst() async throws {
        let cal = calendar("UTC")
        let now = date("2026-12-16 15:30", in: cal)
        let today = date("2026-12-16 00:00", in: cal)
        let pedometer = FakePedometer(steps: { $0.start == today ? 4212 : 8000 })
        guard case .week(let days) = await StepsReport.make(from: pedometer, until: now, calendar: cal) else {
            return XCTFail("no week")
        }
        XCTAssertEqual(days.map(\.interval), StepDays.lastWeek(until: now, calendar: cal))
        XCTAssertEqual(days.map(\.count.steps), [4212] + Array(repeating: 8000, count: 6))
        XCTAssertEqual(try XCTUnwrap(days[0].count.meters), 4212 * 0.7, accuracy: 0.001)
    }

    /// One day's failed query reads as none walked, not the whole week gone.
    func testADayThatFailsReadsAsZero() async {
        let cal = calendar("UTC")
        let now = date("2026-12-16 15:30", in: cal)
        let pedometer = FakePedometer(failingDay: date("2026-12-14 00:00", in: cal))
        guard case .week(let days) = await StepsReport.make(from: pedometer, until: now, calendar: cal) else {
            return XCTFail("no week")
        }
        XCTAssertEqual(days.map(\.count.steps), [1000, 1000, 0, 1000, 1000, 1000, 1000])
        XCTAssertNil(days[2].count.meters)
    }
}
