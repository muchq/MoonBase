/// Aggregate only. A missing URL doesn't tell us why the song is unavailable.
public struct MusicLibraryCounts: Sendable {
    public enum Result: Sendable {
        case missingURL, protectedAsset, playable, unplayable, unknown
    }

    public private(set) var missingURL = 0
    public private(set) var protectedAsset = 0
    public private(set) var playable = 0
    public private(set) var unplayable = 0
    public private(set) var unknown = 0
    public var withURL: Int { protectedAsset + playable + unplayable + unknown }
    public var total: Int { withURL + missingURL }

    public init() {}

    public mutating func record(_ result: Result) {
        switch result {
        case .missingURL: missingURL += 1
        case .protectedAsset: protectedAsset += 1
        case .playable: playable += 1
        case .unplayable: unplayable += 1
        case .unknown: unknown += 1
        }
    }
}
