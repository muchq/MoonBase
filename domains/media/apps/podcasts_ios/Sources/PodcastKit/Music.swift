import Foundation

public enum MusicSort: String, Sendable {
    case name = "Name"
    case recent = "Recently Added"
    case artist = "Artist"
    /// Stored as "Most Songs" so 0.1.41 preferences still decode.
    case count = "Most Songs"

    /// Field label in the sort menu. Distinct from `rawValue` for `.count`.
    public var title: String { self == .count ? "Song Count" : rawValue }

    public func direction(reversed: Bool) -> String {
        switch self {
        case .name, .artist: reversed ? "Z to A" : "A to Z"
        case .recent: reversed ? "Oldest First" : "Newest First"
        case .count: reversed ? "Fewest Songs" : "Most Songs"
        }
    }
}

public enum MusicSection: String, CaseIterable, Sendable {
    case albums = "Albums", artists = "Artists", songs = "Songs", playlists = "Playlists"

    public var sorts: [MusicSort] {
        switch self {
        case .albums, .songs: [.name, .recent, .artist]
        case .artists, .playlists: [.name, .recent, .count]
        }
    }

    fileprivate var sortKey: SettingKey {
        switch self {
        case .albums: .musicSortAlbums
        case .artists: .musicSortArtists
        case .songs: .musicSortSongs
        case .playlists: .musicSortPlaylists
        }
    }
    fileprivate var reversedKey: SettingKey {
        switch self {
        case .albums: .musicSortAlbumsReversed
        case .artists: .musicSortArtistsReversed
        case .songs: .musicSortSongsReversed
        case .playlists: .musicSortPlaylistsReversed
        }
    }
}

public struct Song: Identifiable, Sendable, Equatable, Codable {
    public let id: UInt64
    public let url: URL
    public let title, artist, album: String
    public let albumID: UInt64
    public let disc, track: Int
    public let duration: TimeInterval
    public let dateAdded: Date
    public let albumArtist: String?

    public init(id: UInt64, url: URL, title: String, artist: String, album: String,
                albumID: UInt64, disc: Int, track: Int, duration: TimeInterval,
                dateAdded: Date = .distantPast, albumArtist: String? = nil) {
        self.id = id
        self.url = url
        self.title = title
        self.artist = artist
        self.album = album
        self.albumID = albumID
        self.disc = disc
        self.track = track
        self.duration = duration
        self.dateAdded = dateAdded
        self.albumArtist = albumArtist
    }

    public func matches(_ query: String) -> Bool {
        query.isEmpty || [title, artist, album].contains { $0.localizedStandardContains(query) }
    }
}

public struct SongGroup: Identifiable, Sendable {
    public let id: UInt64
    public let name: String
    public let songs: [Song]

    public let newestAddition: Date
    public var albumArtist: String { songs.first?.albumArtist ?? songs.first?.artist ?? "" }

    public init(id: UInt64, name: String, songs: [Song]) {
        self.id = id
        self.name = name
        self.songs = songs
        newestAddition = songs.lazy.map(\.dateAdded).max() ?? .distantPast
    }
}

public struct MusicCatalog: Sendable {
    /// Identifies this immutable scan for views doing background sorts.
    public let id = UUID()
    public let songs: [Song]
    public let albums, artists, playlists: [SongGroup]
    public let byID: [UInt64: Song]

    public init(songs: [Song], playlists: [(UInt64, String, [UInt64])]) {
        let index = Dictionary(songs.map { ($0.id, $0) }, uniquingKeysWith: { first, _ in first })
        byID = index
        self.songs = index.values.sorted {
            let order = $0.title.localizedStandardCompare($1.title)
            return order == .orderedSame ? $0.id < $1.id : order == .orderedAscending
        }
        let ordered = self.songs.sorted { ($0.album, $0.disc, $0.track) < ($1.album, $1.disc, $1.track) }
        albums = Dictionary(grouping: ordered, by: \.albumID).map { id, tracks in
            SongGroup(id: id, name: tracks[0].album, songs: tracks)
        }.sorted(by: Self.byName)
        artists = Dictionary(grouping: ordered, by: \.artist).map { name, tracks in
            SongGroup(id: tracks[0].id, name: name, songs: tracks)
        }.sorted(by: Self.byName)
        self.playlists = playlists.compactMap { id, name, ids in
            let tracks = ids.compactMap { index[$0] }
            return tracks.isEmpty ? nil : SongGroup(id: id, name: name, songs: tracks)
        }.sorted(by: Self.byName)
    }

    private static func byName(_ lhs: SongGroup, _ rhs: SongGroup) -> Bool {
        let order = lhs.name.localizedStandardCompare(rhs.name)
        return order == .orderedSame ? lhs.id < rhs.id : order == .orderedAscending
    }

    // Swap the comparator arguments instead of reversing the result, so
    // reversing a primary key never reverses the names within a tie.
    private func ordered<T>(_ values: [T], reversed: Bool, by before: (T, T) -> Bool) -> [T] {
        values.sorted { reversed ? before($1, $0) : before($0, $1) }
    }

    // Stable sorts retain the index's localized name order for equal keys.
    public func songs(sortedBy sort: MusicSort, reversed: Bool = false) -> [Song] {
        switch sort {
        case .recent: ordered(songs, reversed: reversed) { $0.dateAdded > $1.dateAdded }
        case .artist: ordered(songs, reversed: reversed) { $0.artist.localizedStandardCompare($1.artist) == .orderedAscending }
        case .name, .count: reversed ? Array(songs.reversed()) : songs
        }
    }

    public func groups(in section: MusicSection, sortedBy sort: MusicSort = .name, reversed: Bool = false) -> [SongGroup] {
        let groups = switch section {
        case .albums: albums
        case .artists: artists
        case .playlists: playlists
        case .songs: [SongGroup]()
        }
        switch sort {
        case .name: return reversed ? Array(groups.reversed()) : groups
        case .recent: return ordered(groups, reversed: reversed) { $0.newestAddition > $1.newestAddition }
        case .artist: return ordered(groups, reversed: reversed) { $0.albumArtist.localizedStandardCompare($1.albumArtist) == .orderedAscending }
        case .count: return ordered(groups, reversed: reversed) { $0.songs.count > $1.songs.count }
        }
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
    public func musicSort(for section: MusicSection) -> MusicSort {
        guard let raw = try? setting(section.sortKey), let sort = MusicSort(rawValue: raw),
              section.sorts.contains(sort) else { return .name }
        return sort
    }

    public func setMusicSort(_ sort: MusicSort, for section: MusicSection) {
        guard section.sorts.contains(sort) else { return }
        try? setSetting(section.sortKey, to: sort.rawValue)
    }

    public func reversedMusicSorts(for section: MusicSection) -> Set<MusicSort> {
        let saved = (try? setting(section.reversedKey)) ?? ""
        let values = saved.split(separator: ",").compactMap { MusicSort(rawValue: String($0)) }
        return Set(values).intersection(section.sorts)
    }

    public func setReversedMusicSorts(_ sorts: Set<MusicSort>, for section: MusicSection) {
        let values = section.sorts.filter(sorts.contains).map(\.rawValue)
        try? setSetting(section.reversedKey, to: values.isEmpty ? nil : values.joined(separator: ","))
    }

    public func lastTab() -> AppTab {
        guard let raw = try? setting(.selectedTab), let tab = AppTab(rawValue: raw),
              (try? tabs().contains(tab)) == true else { return .podcasts }
        return tab
    }

    public func selectTab(_ tab: AppTab) {
        try? setSetting(.selectedTab, to: tab.rawValue)
    }

    public func savedMusicQueue() -> MusicQueue? {
        guard let raw = try? setting(.musicQueue),
              let queue = try? JSONDecoder().decode(MusicQueue.self, from: Data(raw.utf8)),
              queue.current != nil else { return nil }
        return queue
    }

    /// The live queue persists edits through MusicPlayer's property observer.
    /// While the catalog loads, also trim and persist the snapshot it will restore.
    public func clearUpcomingMusic(in live: inout MusicQueue, restoring pending: inout MusicQueue?) {
        if var saved = pending {
            saved.keepThroughCurrent()
            pending = saved
            saveMusicQueue(saved)
        }
        live.keepThroughCurrent()
    }

    /// Position writes should stay small even when the queue is the whole library.
    public func saveMusicQueue(_ queue: MusicQueue) {
        if queue.current != nil, let data = try? JSONEncoder().encode(queue) {
            try? setSetting(.musicQueue, to: String(decoding: data, as: UTF8.self))
        } else {
            try? setSetting(.musicQueue, to: nil)
            try? setSetting(.musicPosition, to: nil)
        }
    }

    public func saveMusicPosition(_ position: Double, songID: UInt64) {
        try? setSetting(.musicPosition, to: "\(songID):\(position)")
    }

    public func musicPosition(for song: Song) -> Double {
        guard let raw = try? setting(.musicPosition),
              raw.hasPrefix("\(song.id):"), let seconds = Double(raw.split(separator: ":").last ?? ""),
              seconds.isFinite, seconds > 0, song.duration <= 0 || seconds < song.duration else { return 0 }
        return seconds
    }
}
