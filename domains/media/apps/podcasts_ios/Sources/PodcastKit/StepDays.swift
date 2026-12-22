import Foundation

/// The days the Steps tab counts.
public enum StepDays {
    /// Today so far, then the six days before it, newest first. Calendar days,
    /// midnight to midnight, so a daylight-saving day is 23 or 25 hours.
    public static func lastWeek(until now: Date, calendar: Calendar) -> [DateInterval] {
        let today = calendar.startOfDay(for: now)
        let starts = (0..<7).compactMap { calendar.date(byAdding: .day, value: -$0, to: today) }
        return starts.enumerated().map { index, start in
            DateInterval(start: start, end: index == 0 ? now : starts[index - 1])
        }
    }
}

public struct StepCount: Equatable, Sendable {
    public var steps: Int
    /// Nil where the phone can't tell.
    public var meters: Double?

    public init(steps: Int, meters: Double?) {
        self.steps = steps
        self.meters = meters
    }
}

public enum PedometerError: Error, Equatable {
    case notAuthorized
    case other
}

/// Core Motion's step counter, or a stand-in.
public protocol Pedometer: Sendable {
    var isAvailable: Bool { get }
    /// Motion & Fitness switched off for the app, or not allowed at all.
    var isDenied: Bool { get }
    func count(_ interval: DateInterval) async throws -> StepCount
    /// The running count since `start`, each time it changes.
    func updates(from start: Date) -> AsyncStream<StepCount>
}

public struct StepDay: Equatable, Sendable, Identifiable {
    public let interval: DateInterval
    public let count: StepCount
    public var id: Date { interval.start }

    public init(interval: DateInterval, count: StepCount) {
        self.interval = interval
        self.count = count
    }
}

/// The Steps tab's chart of a week.
public struct StepWeek: Equatable, Sendable {
    /// Oldest first, today last: left to right.
    public let bars: [StepDay]

    /// Newest first, as `StepsReport` gives them; never empty.
    public init(days: [StepDay]) {
        bars = days.reversed()
    }

    public var today: StepDay { bars[bars.count - 1] }

    /// Steps a day to aim for, drawn across the chart.
    public static let target = 10_000

    /// Steps a day, to the nearest step; today so far counts as a day.
    public var average: Int {
        Int((Double(bars.reduce(0) { $0 + $1.count.steps }) / Double(bars.count)).rounded())
    }

    /// Tall enough for the busiest day and the target line.
    public var axis: StepAxis { StepAxis(fitting: max(bars.map(\.count.steps).max() ?? 0, Self.target)) }

    /// The day a touch at `date` picks: the one holding it, or the nearest end.
    public func day(at date: Date) -> StepDay {
        // Half-open: midnight belongs to the day it starts.
        if let day = bars.first(where: { $0.interval.start <= date && date < $0.interval.end }) { return day }
        return date < bars[0].interval.start ? bars[0] : today
    }

    /// The selection after a tap at `date`: that day's start, or nil (the
    /// average) when the tap lands on the day already selected.
    public func toggled(_ selection: Date?, at date: Date) -> Date? {
        let touched = scrubbed(to: date)
        return touched == selection.map(scrubbed(to:)) ? nil : touched
    }

    /// The selection while a drag is at `date`: the start of the day under it.
    public func scrubbed(to date: Date) -> Date { day(at: date).interval.start }

    /// The thumb piano's note for the bar under `date`.
    public func note(at date: Date, in tuning: PianoTuning) -> Double {
        let bar = bars.firstIndex(of: day(at: date)) ?? bars.count - 1
        return tuning.notes(for: bars.map(\.count.steps))[bar]
    }
}

/// A steps axis: gridlines every `step`, ending at `top`.
public struct StepAxis: Equatable, Sendable {
    public let top: Int
    public let step: Int

    public init(top: Int, step: Int) {
        self.top = top
        self.step = step
    }

    /// The smallest 1, 2 or 5 times a power of ten that reaches `steps` in
    /// at most four gridlines, so 13,400 ends at 15,000. At least 1,000.
    public init(fitting steps: Int) {
        let target = max(steps, 1000)
        var scale = 1
        while true {
            for unit in [1, 2, 5] {
                let step = unit * scale
                let lines = (target + step - 1) / step
                if lines <= 4 {
                    self.init(top: lines * step, step: step)
                    return
                }
            }
            scale *= 10
        }
    }
}

/// What the Steps tab shows.
public enum StepsReport: Equatable, Sendable {
    case unavailable
    case denied
    /// Today first.
    case week([StepDay])

    /// A day whose query fails reads as none walked; a refusal anywhere means no access.
    public static func make(from pedometer: Pedometer, until now: Date, calendar: Calendar) async -> StepsReport {
        guard pedometer.isAvailable else { return .unavailable }
        guard !pedometer.isDenied else { return .denied }
        var days: [StepDay] = []
        for interval in StepDays.lastWeek(until: now, calendar: calendar) {
            do {
                days.append(StepDay(interval: interval, count: try await pedometer.count(interval)))
            } catch PedometerError.notAuthorized {
                return .denied
            } catch {
                days.append(StepDay(interval: interval, count: StepCount(steps: 0, meters: nil)))
            }
        }
        return .week(days)
    }

    /// The week once, then again each time today's count changes; nothing
    /// else changes before midnight.
    public static func live(from pedometer: Pedometer, until now: Date, calendar: Calendar) -> AsyncStream<StepsReport> {
        AsyncStream { continuation in
            let task = Task {
                let report = await make(from: pedometer, until: now, calendar: calendar)
                continuation.yield(report)
                guard case .week(var days) = report, let today = days.first else { return continuation.finish() }
                for await count in pedometer.updates(from: today.interval.start) {
                    days[0] = StepDay(interval: today.interval, count: count)
                    continuation.yield(.week(days))
                }
                continuation.finish()
            }
            continuation.onTermination = { _ in task.cancel() }
        }
    }
}
