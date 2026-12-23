import Foundation

/// Display strings for playback times.
public enum Clock {
    /// `M:SS`, or `H:MM:SS` from an hour up. Garbage reads as zero.
    public static func format(_ seconds: TimeInterval) -> String {
        let total = seconds.isFinite ? max(0, Int(seconds)) : 0
        let (h, m, s) = (total / 3600, total / 60 % 60, total % 60)
        return h > 0 ? String(format: "%d:%02d:%02d", h, m, s) : String(format: "%d:%02d", m, s)
    }

    /// How far through, 0 to 1; 0 while the length is unknown.
    public static func progress(position: TimeInterval, duration: TimeInterval?) -> Double {
        guard let duration, duration > 0, position.isFinite else { return 0 }
        return min(max(position / duration, 0), 1)
    }

    /// "1 hr 5 min left", or nil when unknown or done.
    public static func remaining(position: TimeInterval, duration: TimeInterval?) -> String? {
        guard let duration, duration > position else { return nil }
        let minutes = Int(((duration - position) / 60).rounded(.up))
        let (h, m) = (minutes / 60, minutes % 60)
        switch (h, m) {
        case (0, _): return "\(m) min left"
        case (_, 0): return "\(h) hr left"
        default: return "\(h) hr \(m) min left"
        }
    }

    /// How far into an episode you are, 0 to 1, once started and until played.
    public static func listened(position: TimeInterval, duration: TimeInterval?, isPlayed: Bool) -> Double? {
        guard !isPlayed, position > 0, let duration, duration > position else { return nil }
        return progress(position: position, duration: duration)
    }

    /// "Played", the time left in one you've started, or its length.
    public static func status(position: TimeInterval, duration: TimeInterval?, isPlayed: Bool) -> String? {
        if isPlayed { return "Played" }
        if listened(position: position, duration: duration, isPlayed: false) != nil {
            return remaining(position: position, duration: duration)
        }
        return duration.map(format)
    }
}
