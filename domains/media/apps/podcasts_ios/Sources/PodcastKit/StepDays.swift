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
}

public struct StepDay: Equatable, Sendable, Identifiable {
    public let interval: DateInterval
    public let count: StepCount
    public var id: Date { interval.start }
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
}
