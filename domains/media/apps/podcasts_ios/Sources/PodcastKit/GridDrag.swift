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

    public mutating func end() {
        dragging = nil
        heldOver = nil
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
