import CoreMotion
import PodcastKit

/// Core Motion's step counter. The first query is what asks for Motion & Fitness.
final class CorePedometer: Pedometer, @unchecked Sendable {
    private let pedometer = CMPedometer()

    var isAvailable: Bool { CMPedometer.isStepCountingAvailable() }

    var isDenied: Bool { [.denied, .restricted].contains(CMPedometer.authorizationStatus()) }

    func count(_ interval: DateInterval) async throws -> StepCount {
        try await withCheckedThrowingContinuation { continuation in
            pedometer.queryPedometerData(from: interval.start, to: interval.end) { data, error in
                if let error = error as NSError? {
                    let refused = error.domain == CMErrorDomain && error.code == Int(CMErrorMotionActivityNotAuthorized.rawValue)
                    continuation.resume(throwing: refused ? PedometerError.notAuthorized : PedometerError.other)
                } else {
                    continuation.resume(returning: StepCount(steps: data?.numberOfSteps.intValue ?? 0,
                                                             meters: data?.distance?.doubleValue))
                }
            }
        }
    }
}

extension CorePedometer {
    /// Each stream has its own counter, so stopping one (at midnight, say)
    /// never stops the one that replaces it.
    func updates(from start: Date) -> AsyncStream<StepCount> {
        AsyncStream { continuation in
            let live = LiveCounter()
            live.pedometer.startUpdates(from: start) { data, _ in
                guard let data else { return }
                continuation.yield(StepCount(steps: data.numberOfSteps.intValue, meters: data.distance?.doubleValue))
            }
            continuation.onTermination = { _ in live.pedometer.stopUpdates() }
        }
    }
}

/// CMPedometer is thread-safe but not marked Sendable.
private final class LiveCounter: @unchecked Sendable {
    let pedometer = CMPedometer()
}

/// `-demo`: the simulator counts no steps, so a made-up week for UI tests and screenshots.
struct DemoPedometer: Pedometer {
    let isAvailable = true
    let isDenied = false

    func count(_ interval: DateInterval) async throws -> StepCount {
        let day = Int(interval.start.timeIntervalSinceReferenceDate / 86_400)
        let steps = interval.end > .now.addingTimeInterval(-60) ? 4212 : 5000 + day % 7 * 731
        return StepCount(steps: steps, meters: Double(steps) * 0.72)
    }

    /// Nothing walks in the simulator.
    func updates(from start: Date) -> AsyncStream<StepCount> {
        AsyncStream { _ in }
    }
}
