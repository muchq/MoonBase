import Foundation

/// How far an on-device transcription has got: first the speech model's
/// download, the first time, then the episode itself. A nil fraction is
/// progress that can't be measured.
public enum TranscribeProgress: Equatable, Sendable {
    case preparing(Double?), transcribing(Double?)

    public var fraction: Double? {
        switch self {
        case .preparing(let fraction), .transcribing(let fraction): fraction
        }
    }

    public var title: String {
        let stage = switch self {
        case .preparing: "Downloading speech model…"
        case .transcribing: "Transcribing…"
        }
        return fraction.map { "\(stage) \(Int(($0 * 100).rounded(.down)))%" } ?? stage
    }

    /// Speech heard up to `through` seconds of an episode `duration` long.
    public static func heard(through: TimeInterval, of duration: TimeInterval) -> Self {
        guard duration.isFinite, duration > 0, through.isFinite else { return .transcribing(nil) }
        return .transcribing(min(max(through / duration, 0), 1))
    }

    /// Reports can arrive out of order: the bar never goes back a stage, nor
    /// back within one, nor from a measure to none.
    public static func advancing(_ current: Self?, to next: Self) -> Self {
        guard let current else { return next }
        if next.stage != current.stage { return next.stage > current.stage ? next : current }
        guard let now = current.fraction else { return next }
        return .init(stage: current.stage, fraction: max(now, next.fraction ?? now))
    }

    private var stage: Int {
        switch self {
        case .preparing: 0
        case .transcribing: 1
        }
    }

    private init(stage: Int, fraction: Double?) {
        self = stage == 0 ? .preparing(fraction) : .transcribing(fraction)
    }
}
