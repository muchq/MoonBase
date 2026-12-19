import Foundation

public enum MusicSection: String, CaseIterable, Sendable {
    case albums = "Albums", artists = "Artists", songs = "Songs", playlists = "Playlists"
}

public struct Song: Identifiable, Sendable, Equatable, Codable {
    public let id: UInt64
    public let url: URL
    public let title, artist, album: String
    public let albumID: UInt64
    public let disc, track: Int
    public let duration: TimeInterval

    public init(id: UInt64, url: URL, title: String, artist: String, album: String,
                albumID: UInt64, disc: Int, track: Int, duration: TimeInterval) {
        self.id = id
        self.url = url
        self.title = title
        self.artist = artist
        self.album = album
        self.albumID = albumID
        self.disc = disc
        self.track = track
        self.duration = duration
    }

    public func matches(_ query: String) -> Bool {
        query.isEmpty || [title, artist, album].contains { $0.localizedStandardContains(query) }
    }
}

public struct SongGroup: Identifiable, Sendable {
    public let id: UInt64
    public let name: String
    public let songs: [Song]

    public init(id: UInt64, name: String, songs: [Song]) {
        self.id = id
        self.name = name
        self.songs = songs
    }
}

public struct MusicCatalog: Sendable {
    public let songs: [Song]
    public let albums, artists, playlists: [SongGroup]
    public let byID: [UInt64: Song]

    public init(songs: [Song], playlists: [(UInt64, String, [UInt64])]) {
        let index = Dictionary(songs.map { ($0.id, $0) }, uniquingKeysWith: { first, _ in first })
        byID = index
        self.songs = index.values.sorted { $0.title.localizedStandardCompare($1.title) == .orderedAscending }
        let ordered = self.songs.sorted { ($0.album, $0.disc, $0.track) < ($1.album, $1.disc, $1.track) }
        albums = Dictionary(grouping: ordered, by: \.albumID).map { id, tracks in
            SongGroup(id: id, name: tracks[0].album, songs: tracks)
        }.sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
        artists = Dictionary(grouping: ordered, by: \.artist).map { name, tracks in
            SongGroup(id: tracks[0].id, name: name, songs: tracks)
        }.sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
        self.playlists = playlists.compactMap { id, name, ids in
            let tracks = ids.compactMap { index[$0] }
            return tracks.isEmpty ? nil : SongGroup(id: id, name: name, songs: tracks)
        }
    }
}

/// Queue positions distinguish repeated occurrences of a song in a playlist.
public struct MusicQueue: Sendable, Codable, Equatable {
    public enum RepeatMode: String, Sendable, Codable { case off, all, one }
    public var repeatMode = RepeatMode.off
    public private(set) var ids: [UInt64] = []
    public private(set) var index = 0
    public var current: UInt64? { ids.indices.contains(index) ? ids[index] : nil }
    public var upcoming: ArraySlice<UInt64> { ids.dropFirst(index + 1) }

    public init() {}

    public mutating func start(_ songs: [UInt64], at offset: Int) {
        guard songs.indices.contains(offset) else { return }
        ids = songs
        index = offset
    }

    public mutating func enqueue(_ id: UInt64, next: Bool) {
        ids.insert(id, at: next ? min(index + 1, ids.count) : ids.count)
    }

    public mutating func remove(at offset: Int) {
        if upcoming.indices.contains(offset) { ids.remove(at: offset) }
    }

    public mutating func select(_ offset: Int) {
        if ids.indices.contains(offset) { index = offset }
    }

    public mutating func advance(automatic: Bool) -> Bool {
        guard current != nil else { return false }
        if automatic && repeatMode == .one { return true }
        if index + 1 < ids.count { index += 1; return true }
        if repeatMode == .all { index = 0; return true }
        return false
    }

    public mutating func retainAvailable(_ available: Set<UInt64>) {
        guard let current, available.contains(current) else { self = MusicQueue(); return }
        index = ids.prefix(index).filter { available.contains($0) }.count
        ids.removeAll { !available.contains($0) }
    }
}

/// Opening Music opts into foreground checks even if the first request was denied.
/// Library notifications, in contrast, require authorization.
public struct MusicAccess: Sendable {
    public enum ObservationChange { case begin, end, none }
    public private(set) var opened = false
    private var observing = false

    public init() {}

    public mutating func checked(authorized: Bool) -> ObservationChange {
        opened = true
        guard authorized != observing else { return .none }
        observing = authorized
        return authorized ? .begin : .end
    }
}

/// Keep the sorted index in Caches. Album, artist and playlist rows reference
/// the same tracks, so only encode each song once.
extension MusicCatalog {
    private struct Snapshot: Codable {
        struct Group: Codable {
            let id: UInt64
            let name: String
            let ids: [UInt64]
            init(_ group: SongGroup) {
                id = group.id
                name = group.name
                ids = group.songs.map(\.id)
            }

            func expand(_ index: [UInt64: Song]) -> SongGroup {
                SongGroup(id: id, name: name, songs: ids.compactMap { index[$0] })
            }
        }

        let modified: Date
        let songs: [Song]
        let albums, artists, playlists: [Group]
    }

    public func saveIndex(to url: URL, modified: Date) throws {
        let snapshot = Snapshot(modified: modified, songs: songs, albums: albums.map(Snapshot.Group.init),
                                artists: artists.map(Snapshot.Group.init), playlists: playlists.map(Snapshot.Group.init))
        let data = try JSONEncoder().encode(snapshot)
        try Task.checkCancellation()
        try data.write(to: url, options: .atomic)
    }

    public init?(indexAt url: URL, modified: Date) {
        guard let data = try? Data(contentsOf: url),
              let snapshot = try? JSONDecoder().decode(Snapshot.self, from: data),
              snapshot.modified == modified else { return nil }
        songs = snapshot.songs
        let index = Dictionary(songs.map { ($0.id, $0) }, uniquingKeysWith: { first, _ in first })
        byID = index
        albums = snapshot.albums.map { $0.expand(index) }
        artists = snapshot.artists.map { $0.expand(index) }
        playlists = snapshot.playlists.map { $0.expand(index) }
    }
}

extension Library {
    public func lastTab() -> AppTab {
        guard let raw = try? setting("selected_tab"), let tab = AppTab(rawValue: raw),
              (try? tabs().contains(tab)) == true else { return .podcasts }
        return tab
    }

    public func selectTab(_ tab: AppTab) {
        try? setSetting("selected_tab", to: tab.rawValue)
    }

    public func savedMusicQueue() -> MusicQueue? {
        guard let raw = try? setting("music_queue"),
              let queue = try? JSONDecoder().decode(MusicQueue.self, from: Data(raw.utf8)),
              queue.current != nil else { return nil }
        return queue
    }

    /// Position writes should stay small even when the queue is the whole library.
    public func saveMusicQueue(_ queue: MusicQueue) {
        if queue.current != nil, let data = try? JSONEncoder().encode(queue) {
            try? setSetting("music_queue", to: String(decoding: data, as: UTF8.self))
        } else {
            try? setSetting("music_queue", to: nil)
            try? setSetting("music_position", to: nil)
        }
    }

    public func saveMusicPosition(_ position: Double, songID: UInt64) {
        try? setSetting("music_position", to: "\(songID):\(position)")
    }

    public func musicPosition(for song: Song) -> Double {
        guard let raw = try? setting("music_position"),
              raw.hasPrefix("\(song.id):"), let seconds = Double(raw.split(separator: ":").last ?? ""),
              seconds.isFinite, seconds > 0, song.duration <= 0 || seconds < song.duration else { return 0 }
        return seconds
    }
}
