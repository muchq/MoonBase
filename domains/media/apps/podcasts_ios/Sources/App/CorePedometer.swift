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

/// `-demo`: the simulator counts no steps, so a made-up week for UI tests and screenshots.
struct DemoPedometer: Pedometer {
    let isAvailable = true
    let isDenied = false

    func count(_ interval: DateInterval) async throws -> StepCount {
        let day = Int(interval.start.timeIntervalSinceReferenceDate / 86_400)
        let steps = interval.end > .now.addingTimeInterval(-60) ? 4212 : 5000 + day % 7 * 731
        return StepCount(steps: steps, meters: Double(steps) * 0.72)
    }
}
