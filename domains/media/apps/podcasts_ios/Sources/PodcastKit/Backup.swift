import Foundation

public enum BackupError: LocalizedError, Equatable {
    case newer

    public var errorDescription: String? { "It was made by a newer version of TippyCasts. Update the app and try again." }
}

/// What a backup holds beyond the subscriptions: one namespaced element in the
/// OPML's head, which other apps skip. Rows are named by feed and guid, since
/// their ids mean nothing on another phone.
struct Backup: Codable {
    struct Show: Codable {
        var feed: URL
        var autoDownload: Bool
        var deletesPlayed: Bool?
        var autoTranscribes: Bool?
        var speed: Float?
        var pastel: Int64
        var episodes: [SavedEpisode]
        /// Set for one that's only been played from its preview; older versions skip it.
        var unsubscribedTitle: String?
    }

    /// Enough to list and play it before its feed loads, or if the feed has dropped it.
    struct SavedEpisode: Codable {
        var guid: String
        var title: String
        var audio: URL
        var duration: TimeInterval?
        var published: Date?
        var position: TimeInterval
        var played: Date?
    }

    struct EpisodeName: Codable, Hashable {
        var feed: URL
        var guid: String
    }

    enum Item: Codable {
        case episode(EpisodeName), replay(EpisodeName), sound(TimedMix)
    }

    struct Playlist: Codable {
        var name: String
        var items: [Item]
    }

    var settings: [String: String]
    var shows: [Show]
    var current: EpisodeName?
    var upNext: [Item]
    var playlists: [Playlist]

    private static let version = 1
    private static let element = "tippycasts:backup"

    func xml() throws -> String {
        let encoder = JSONEncoder()
        encoder.outputFormatting = .withoutEscapingSlashes
        let json = OPML.escapedText(String(decoding: try encoder.encode(self), as: UTF8.self))
        return #"<\#(Self.element) xmlns:tippycasts="https://tippycasts.uk/backup" version="\#(Self.version)">\#(json)</\#(Self.element)>"#
    }

    /// Nil for an OPML file without one.
    static func read(from opml: Data) throws -> Backup? {
        guard let element = try XMLElement.parse(opml).child("head")?.child(element) else { return nil }
        guard let version = element.attributes["version"].flatMap(Int.init), version <= Self.version else { throw BackupError.newer }
        return try JSONDecoder().decode(Backup.self, from: Data(element.text.utf8))
    }
}

extension Library {
    /// The subscriptions as a plain export has them, plus listening history,
    /// Up Next, playlists and settings.
    public func exportBackup() throws -> Data { try OPML.export(subscriptions(), backup: backup().xml()) }

    private func backup() throws -> Backup {
        let shows = try podcasts() + unsubscribedPodcasts()
        let feeds = Dictionary(uniqueKeysWithValues: shows.map { ($0.id, $0.feedURL) })
        var saved = Dictionary(uniqueKeysWithValues: try episodesWithHistory().map { ($0.id, $0) })
        func name(_ id: Int64) throws -> Backup.EpisodeName? {
            guard let episode = try saved[id] ?? episode(id: id), let feed = feeds[episode.podcastID] else { return nil }
            saved[id] = episode
            return Backup.EpisodeName(feed: feed, guid: episode.guid)
        }
        // Songs are ids in this phone's music library.
        func items(_ items: [PlayableItem]) throws -> [Backup.Item] {
            try items.compactMap { item in
                switch item {
                case .episode(let id): try name(id).map(Backup.Item.episode)
                case .replayEpisode(let id): try name(id).map(Backup.Item.replay)
                case .sound(let mix): .sound(mix)
                case .song: nil
                }
            }
        }
        let current = try nowPlayingID().flatMap(name)
        let upNext = try items(upNext())
        let playlists = try mixedPlaylists().map { Backup.Playlist(name: $0.name, items: try items($0.items)) }
        let episodes = Dictionary(grouping: saved.values.sorted { $0.id < $1.id }, by: \.podcastID)
        var settings: [String: String] = [:]
        for key in SettingKey.allCases where key.isBackedUp { settings[key.rawValue] = try setting(key) }
        return Backup(settings: settings, shows: shows.map { show in
            Backup.Show(feed: show.feedURL, autoDownload: show.autoDownload, deletesPlayed: show.deletesPlayed,
                        autoTranscribes: show.autoTranscribes, speed: show.speed, pastel: show.randomPastel.rawValue,
                        episodes: (episodes[show.id] ?? []).map {
                            Backup.SavedEpisode(guid: $0.guid, title: $0.title, audio: $0.audioURL, duration: $0.duration,
                                                published: $0.publishedAt, position: $0.position, played: $0.playedAt)
                        }, unsubscribedTitle: show.isSubscribed ? nil : show.title)
        }, current: current, upNext: upNext, playlists: playlists)
    }

    /// Whether importing it could replace settings the user may want to keep.
    public func asksBeforeImporting(_ data: Data) throws -> Bool {
        try Backup.read(from: data) != nil && !(podcasts().isEmpty && folders().isEmpty)
    }

    /// Adds what's missing from an OPML file, and all else a backup holds.
    /// What's already here stays, except settings when they're to be replaced.
    /// Returns whether the background's photo has to be chosen again.
    @discardableResult
    public func importOPML(_ data: Data, replacingSettings: Bool = false) throws -> Bool {
        let subscriptions = try OPML.parse(data)
        guard let backup = try Backup.read(from: data) else {
            try add(subscriptions)
            return false
        }
        return try transaction {
            let known = Set(try podcasts().map(\.feedURL))
            try add(subscriptions)
            var ids = Dictionary(uniqueKeysWithValues: try podcasts().map { ($0.feedURL, $0.id) })
            var episodes: [Backup.EpisodeName: Int64] = [:]
            for show in backup.shows {
                if ids[show.feed] == nil, let title = show.unsubscribedTitle, URL(web: show.feed.absoluteString) != nil {
                    ids[show.feed] = try addUnsubscribed(feedURL: show.feed, title: title)
                }
                guard let id = ids[show.feed] else { continue }
                if show.unsubscribedTitle == nil, replacingSettings || !known.contains(show.feed) {
                    try setAutoDownload(show.autoDownload, podcastID: id)
                    try setDeletesPlayed(show.deletesPlayed, podcastID: id)
                    try setAutoTranscribes(show.autoTranscribes, podcastID: id)
                    try setSpeed(show.speed, podcastID: id)
                    try setRandomPastel(PodcastPastelPreference(rawValue: show.pastel) ?? .followDefault, podcastID: id)
                }
                for episode in show.episodes where URL(web: episode.audio.absoluteString) != nil {
                    episodes[Backup.EpisodeName(feed: show.feed, guid: episode.guid)] = try restore(episode, podcastID: id)
                }
            }
            func items(_ items: [Backup.Item]) -> [PlayableItem] {
                items.compactMap { item in
                    switch item {
                    case .episode(let name): episodes[name].map(PlayableItem.episode)
                    case .replay(let name): episodes[name].map(PlayableItem.replayEpisode)
                    case .sound(let mix): .sound(mix)
                    }
                }
            }
            if try nowPlayingID() == nil, let current = backup.current.flatMap({ episodes[$0] }) {
                try setSetting(.nowPlaying, to: String(current))
            }
            let (playing, queued) = (try nowPlayingID(), try upNext())
            let queuedIDs = Set(queued.compactMap(\.episodeID))
            try setUpNext(queued + items(backup.upNext).filter { item in
                item.episodeID.map { $0 != playing && !queuedIDs.contains($0) } ?? !queued.contains(item)
            })
            let taken = try mixedPlaylists().map(\.name)
            for playlist in backup.playlists where !taken.contains(where: { $0.localizedCaseInsensitiveCompare(playlist.name) == .orderedSame }) {
                let items = items(playlist.items)
                if !items.isEmpty { try savePlaylist(MixedPlaylist(name: playlist.name, items: items)) }
            }
            return try replacingSettings && replaceSettings(with: backup.settings)
        }
    }

    /// One the backup doesn't have goes back to its default.
    private func replaceSettings(with settings: [String: String]) throws -> Bool {
        let hadPhoto = settings[SettingKey.background.rawValue] == Background.photo.rawValue
        for key in SettingKey.allCases where key.isBackedUp && !(key == .background && hadPhoto) {
            try setSetting(key, to: settings[key.rawValue])
        }
        return try hadPhoto && background() != .photo
    }
}
