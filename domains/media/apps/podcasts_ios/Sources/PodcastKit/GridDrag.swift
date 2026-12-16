import Foundation

/// A tile dragged across the grid. Held over another tile it takes that
/// tile's place, once: a held finger reports many times, and after the move
/// the dragged tile is the one under it. A gap between tiles changes nothing.
public struct GridDrag: Sendable {
    public private(set) var dragging: String?
    private var heldOver: String?

    public init() {}

    public mutating func begin(_ id: String) {
        dragging = id
        heldOver = id
    }

    /// The move to make, if any: `id` takes `target`'s place.
    public mutating func over(_ target: String?) -> (id: String, target: String)? {
        guard let dragging, let target, target != heldOver else { return nil }
        heldOver = target
        return target == dragging ? nil : (dragging, target)
    }

    /// How long a tile is held over one it can go into before that one is
    /// highlighted; passing over doesn't count.
    public static let dwell = 0.5
    /// The tile a drop now would put the dragged one into.
    public private(set) var filing: String?

    /// Each moment the finger is over `target`. Whether the dragged tile can
    /// go `into` it is asked once per target. True when `filing` changes.
    public mutating func hover(_ target: String?, at now: Double, into: (String) -> Bool) -> Bool {
        let was = filing
        if dragging == nil || target == nil {
            waiting = nil
            filing = nil
        } else if let target, waiting?.target != target {
            waiting = (target, into(target) ? now : nil)
            filing = nil
        } else if let since = waiting?.since, now - since >= Self.dwell {
            filing = target
        }
        return filing != was
    }

    /// The tile under the finger, and since when, if the dragged one can go into it.
    private var waiting: (target: String, since: Double?)?

    public mutating func end() {
        dragging = nil
        heldOver = nil
        waiting = nil
        filing = nil
    }
}

/// A drag held within `band` of the visible grid's top or bottom scrolls it,
/// faster nearer the edge: points per frame, negative for up.
public enum EdgeScroll {
    public static let band = 60.0
    public static let fastest = 14.0

    public static func step(y: Double, top: Double, bottom: Double) -> Double {
        if y < top + band { return -fastest * min(1, (top + band - y) / band) }
        if y > bottom - band { return fastest * min(1, (y - (bottom - band)) / band) }
        return 0
    }
}
