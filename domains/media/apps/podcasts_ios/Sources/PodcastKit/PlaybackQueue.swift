import Foundation

public protocol SongLookup {
    func song(id: UInt64) -> Song?
}

extension MusicCatalog: SongLookup {
    public func song(id: UInt64) -> Song? { byID[id] }
}

/// Capture the mix when queued so editing the sound machine cannot change it.
public struct TimedMix: Equatable, Sendable, Codable {
    private enum CodingKeys: CodingKey { case white, pink, brown, duration }

    public init(from decoder: Decoder) throws {
        let values = try decoder.container(keyedBy: CodingKeys.self)
        let mix = try SoundMix([.white: values.decode(Float.self, forKey: .white),
                                .pink: values.decode(Float.self, forKey: .pink),
                                .brown: values.decode(Float.self, forKey: .brown)])
        guard let preset = try TimedMix(mix, duration: values.decode(Double.self, forKey: .duration)) else {
            throw DecodingError.dataCorruptedError(forKey: .duration, in: values, debugDescription: "Invalid timed mix")
        }
        self = preset
    }

    public func encode(to encoder: Encoder) throws {
        var values = encoder.container(keyedBy: CodingKeys.self)
        try values.encode(mix.level(.white), forKey: .white)
        try values.encode(mix.level(.pink), forKey: .pink)
        try values.encode(mix.level(.brown), forKey: .brown)
        try values.encode(duration, forKey: .duration)
    }

    public let mix: SoundMix
    public let duration: TimeInterval

    public init?(_ mix: SoundMix, duration: TimeInterval) {
        guard !mix.isSilent, duration.isFinite, duration > 0 else { return nil }
        self.mix = mix
        self.duration = duration
    }
}

public enum PlayableItem: Equatable, Sendable, Codable {
    var episodeID: Int64? {
        switch self {
        case let .episode(id), let .replayEpisode(id): id
        case .song, .sound: nil
        }
    }

    case episode(Int64)
    /// A saved playlist explicitly asks to play even a finished episode.
    case replayEpisode(Int64)
    case song(UInt64)
    case sound(TimedMix)
}

public typealias MixedQueue = PlaybackQueue<PlayableItem>

/// Queue positions distinguish repeated occurrences of an item in a playlist.
public struct PlaybackQueue<Item: Sendable & Equatable>: Sendable, Equatable {
    public enum RepeatMode: String, Sendable, Codable { case off, all, one }
    public var repeatMode = RepeatMode.off
    public private(set) var items: [Item] = []
    public private(set) var index = 0
    public var current: Item? { items.indices.contains(index) ? items[index] : nil }
    public var upcoming: ArraySlice<Item> { items.dropFirst(index + 1) }

    public init() {}

    public mutating func start(_ entries: [Item], at offset: Int) {
        guard entries.indices.contains(offset) else { return }
        items = entries
        index = offset
    }

    public mutating func enqueue(_ item: Item, next: Bool) {
        enqueue(contentsOf: [item], next: next)
    }

    public mutating func enqueue(contentsOf entries: [Item], next: Bool) {
        items.insert(contentsOf: entries, at: next ? min(index + 1, items.count) : items.count)
    }

    public mutating func remove(at offset: Int) {
        if upcoming.indices.contains(offset) { items.remove(at: offset) }
    }

    public mutating func select(_ offset: Int) {
        if items.indices.contains(offset) { index = offset }
    }

    public mutating func advance(automatic: Bool) -> Bool {
        guard current != nil else { return false }
        if automatic && repeatMode == .one { return true }
        if index + 1 < items.count { index += 1; return true }
        if repeatMode == .all { index = 0; return true }
        return false
    }
}

// Preserve the original MusicQueue wire format.
extension PlaybackQueue: Codable where Item: Codable {
    private enum CodingKeys: String, CodingKey {
        case items = "ids", index, repeatMode
    }
}

public typealias MusicQueue = PlaybackQueue<UInt64>

extension PlaybackQueue where Item == UInt64 {
    public var ids: [UInt64] { items }

    public mutating func keepThroughCurrent() {
        guard current != nil else { return }
        items.removeSubrange((index + 1)...)
    }

    public mutating func retainAvailable(_ available: Set<UInt64>) {
        guard let current, available.contains(current) else { self = MusicQueue(); return }
        index = items.prefix(index).filter { available.contains($0) }.count
        items.removeAll { !available.contains($0) }
    }
}

extension PlaybackQueue where Item == PlayableItem {
    /// Skip deleted tracks even in repeat-one mode. Bound the search when
    /// repeat-all wraps around a playlist with no available songs.
    public mutating func skipMissingSongs(in music: any SongLookup) -> Bool {
        for _ in items.indices {
            guard case let .song(id) = current else { return current != nil }
            if music.song(id: id) != nil { return true }
            if !advance(automatic: false) { break }
        }
        return false
    }
}
