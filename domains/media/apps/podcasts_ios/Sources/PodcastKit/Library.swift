import Foundation

public struct Validators: Equatable, Sendable {
    public var etag: String?
    public var lastModified: String?

    public init(etag: String? = nil, lastModified: String? = nil) {
        self.etag = etag
        self.lastModified = lastModified
    }
}

public struct Podcast: Identifiable, Equatable, Sendable {
    public var id: Int64
    public var feedURL: URL
    public var title: String
    public var author: String?
    public var summary: String?
    public var artworkURL: URL?
    public var validators: Validators
    public var lastRefreshedAt: Date?
    /// Episodes that arrive in a refresh are queued for download.
    public var autoDownload: Bool
    /// Nil is unfiled; a podcast is in at most one folder.
    public var folderID: Int64?
    /// Overrides Settings' delete-once-played for this show; nil follows it.
    public var deletesPlayed: Bool?
    /// Overrides the default speed for this show; nil follows it.
    public var speed: Float?
    public var randomPastel: PodcastPastelPreference = .followDefault
    /// Overrides Settings' transcribe-downloads for this show; nil follows it.
    public var autoTranscribes: Bool?
    /// False for one only played from its preview.
    public var isSubscribed = true
}

extension Podcast {
    /// Podcasts in which every word of `query` is in the title or author,
    /// ignoring case and accents, in the order given. A blank query matches all.
    public static func matching(_ query: String, in podcasts: some Sequence<Podcast>) -> [Podcast] {
        let words = query.split(whereSeparator: \.isWhitespace)
        return podcasts.filter { podcast in
            let haystack = [podcast.title, podcast.author ?? ""].joined(separator: "\n")
            return words.allSatisfy { haystack.range(of: $0, options: [.caseInsensitive, .diacriticInsensitive]) != nil }
        }
    }
}

public struct Folder: Identifiable, Hashable, Sendable {
    public var id: Int64
    public var name: String
}

public enum FolderError: Error, Equatable {
    case emptyName
    case nameTaken
}

/// A finished download. `file` is relative to the downloads directory, whose
/// absolute path changes across app updates.
public struct DownloadRecord: Equatable, Sendable {
    public var file: String
    public var bytes: Int64
    public var downloadedAt: Date
}

public struct Episode: Identifiable, Equatable, Sendable {
    public var id: Int64
    public var podcastID: Int64
    public var guid: String
    public var title: String
    public var summary: String?
    public var audioURL: URL
    public var duration: TimeInterval?
    public var publishedAt: Date?
    public var artworkURL: URL?
    public var transcripts: [TranscriptLink]
    public var position: TimeInterval
    public var playedAt: Date?
    /// Requested, by the user or auto-download; pending until `download` is set.
    public var wantsDownload: Bool
    public var download: DownloadRecord?
    /// Fetched only because it played; not one of the user's downloads.
    public var downloadIsCache = false

    public var isPlayed: Bool { playedAt != nil }
}

/// Subscriptions, episodes and listening state. Thread-safe through its
/// `Database`; it holds no other state. Episodes are keyed by
/// (podcast, guid); a feed dropping an episode does not delete it.
public final class Library: @unchecked Sendable {
    private let db: Database

    /// Append-only: a shipped step is never edited.
    static let migrations = [
        """
        CREATE TABLE podcast(
            id INTEGER PRIMARY KEY,
            feed_url TEXT NOT NULL UNIQUE,
            title TEXT NOT NULL,
            author TEXT,
            summary TEXT,
            artwork_url TEXT,
            etag TEXT,
            last_modified TEXT,
            last_refreshed_at REAL
        );
        CREATE TABLE episode(
            id INTEGER PRIMARY KEY,
            podcast_id INTEGER NOT NULL REFERENCES podcast(id) ON DELETE CASCADE,
            guid TEXT NOT NULL,
            title TEXT NOT NULL,
            summary TEXT,
            audio_url TEXT NOT NULL,
            duration REAL,
            published_at REAL,
            artwork_url TEXT,
            transcripts TEXT NOT NULL DEFAULT '[]',
            position REAL NOT NULL DEFAULT 0,
            played_at REAL,
            UNIQUE(podcast_id, guid)
        );
        CREATE INDEX episode_by_date ON episode(podcast_id, published_at DESC);
        """,
        """
        ALTER TABLE podcast ADD COLUMN auto_download INTEGER NOT NULL DEFAULT 0;
        ALTER TABLE episode ADD COLUMN download_wanted INTEGER NOT NULL DEFAULT 0;
        ALTER TABLE episode ADD COLUMN download_file TEXT;
        ALTER TABLE episode ADD COLUMN download_bytes INTEGER;
        ALTER TABLE episode ADD COLUMN downloaded_at REAL;
        CREATE TABLE setting(key TEXT PRIMARY KEY, value);
        """,
        """
        CREATE TABLE folder(id INTEGER PRIMARY KEY, name TEXT NOT NULL, key TEXT NOT NULL UNIQUE);
        ALTER TABLE podcast ADD COLUMN folder_id INTEGER REFERENCES folder(id) ON DELETE SET NULL;
        """,
        """
        ALTER TABLE podcast ADD COLUMN position INTEGER NOT NULL DEFAULT 0;
        UPDATE podcast SET position = id;
        ALTER TABLE folder ADD COLUMN position INTEGER NOT NULL DEFAULT 0;
        UPDATE folder SET position = id;
        """,
        """
        CREATE TABLE transcript(
            episode_id INTEGER PRIMARY KEY REFERENCES episode(id) ON DELETE CASCADE,
            source TEXT NOT NULL
        );
        CREATE TABLE cue(
            id INTEGER PRIMARY KEY,
            episode_id INTEGER NOT NULL REFERENCES transcript(episode_id) ON DELETE CASCADE,
            start REAL NOT NULL,
            end REAL NOT NULL,
            speaker TEXT,
            text TEXT NOT NULL
        );
        CREATE INDEX cue_by_episode ON cue(episode_id, start);
        CREATE VIRTUAL TABLE cue_text USING fts5(text, content = 'cue', content_rowid = 'id');
        CREATE TRIGGER cue_added AFTER INSERT ON cue BEGIN
            INSERT INTO cue_text(rowid, text) VALUES (new.id, new.text);
        END;
        CREATE TRIGGER cue_removed AFTER DELETE ON cue BEGIN
            INSERT INTO cue_text(cue_text, rowid, text) VALUES ('delete', old.id, old.text);
        END;
        """,
        "ALTER TABLE episode ADD COLUMN download_cache INTEGER NOT NULL DEFAULT 0;",
        """
        ALTER TABLE podcast ADD COLUMN delete_played INTEGER;
        ALTER TABLE podcast ADD COLUMN speed REAL;
        """,
        "ALTER TABLE podcast ADD COLUMN random_pastel INTEGER NOT NULL DEFAULT 0;",
        "ALTER TABLE podcast ADD COLUMN auto_transcribe INTEGER;",
        // Keep the effective appearance of every pre-1.0.2 background.
        """
        INSERT OR IGNORE INTO setting(key, value)
        SELECT 'appearance', CASE value WHEN 'lightLandscape' THEN 'light' ELSE 'dark' END
        FROM setting WHERE key = 'background'
          AND value IN ('photo', 'fractal', 'landscape', 'lightLandscape', 'space');
        UPDATE setting SET value = 'landscape' WHERE key = 'background' AND value = 'lightLandscape';
        """,
        "ALTER TABLE episode ADD COLUMN download_if_room INTEGER NOT NULL DEFAULT 0;",
        "ALTER TABLE podcast ADD COLUMN subscribed INTEGER NOT NULL DEFAULT 1;",
    ]

    public init(database: Database) throws {
        db = database
        try db.migrate(Self.migrations)
    }

    /// Subscribes. One that was only played from its preview joins as a new
    /// podcast does, and keeps its listening history.
    @discardableResult
    public func addPodcast(feedURL: URL, title: String?) throws -> Int64 {
        let name = title ?? feedURL.host ?? feedURL.absoluteString
        try db.run("""
            INSERT INTO podcast(feed_url, title, auto_download, position) VALUES (?, ?, ?, \(Self.last("podcast")))
            ON CONFLICT(feed_url) DO UPDATE SET subscribed = 1, auto_download = excluded.auto_download, position = excluded.position
            WHERE subscribed = 0
            """, [.text(feedURL.absoluteString), .text(name), .int(try autoDownloadsNewPodcasts() ? 1 : 0)])
        return try podcastID(feedURL: feedURL)
    }

    /// Stores one episode from a feed's preview, so it plays, queues and
    /// downloads like any other. The feed isn't subscribed to by this: the
    /// library doesn't show it and refreshes skip it.
    public func keep(_ episode: ParsedEpisode, of feed: ParsedFeed, at feedURL: URL) throws -> Episode {
        try db.transaction {
            let id = try addUnsubscribed(feedURL: feedURL, title: feed.title)
            try db.run("UPDATE podcast SET title = ?, author = ?, summary = ?, artwork_url = ? WHERE id = ? AND subscribed = 0",
                       [.text(feed.title), text(feed.author), text(feed.summary), text(feed.artworkURL?.absoluteString), .int(id)])
            try store(episode, podcastID: id, download: false)
            return try db.query("SELECT * FROM episode WHERE podcast_id = ? AND guid = ?", [.int(id), .text(episode.guid)])
                .map(Self.episode)[0]
        }
    }

    /// A podcast that's already here stays as it is, subscribed or not.
    func addUnsubscribed(feedURL: URL, title: String) throws -> Int64 {
        try db.run("INSERT INTO podcast(feed_url, title, subscribed) VALUES (?, ?, 0) ON CONFLICT(feed_url) DO NOTHING",
                   [.text(feedURL.absoluteString), .text(title)])
        return try podcastID(feedURL: feedURL)
    }

    private func podcastID(feedURL: URL) throws -> Int64 {
        try db.query("SELECT id FROM podcast WHERE feed_url = ?", [.text(feedURL.absoluteString)])[0].int("id")!
    }

    /// As the library shows them: folder by folder, then the unfiled ones.
    public func subscriptions() throws -> Subscriptions {
        let shelf = try Shelf(folders: folders(), podcasts: podcasts())
        func feeds(_ podcasts: [Podcast], in folder: String?) -> [OPMLEntry] {
            podcasts.map { OPMLEntry(feedURL: $0.feedURL, title: $0.title, folder: folder) }
        }
        return Subscriptions(folders: shelf.folders.map(\.folder.name),
                             feeds: shelf.folders.flatMap { feeds($0.podcasts, in: $0.folder.name) } + feeds(shelf.unfiled, in: nil))
    }

    public func exportOPML() throws -> Data { try OPML.export(subscriptions()) }

    /// Adds what's missing, reusing folders by name. A podcast that's already
    /// in a folder stays there.
    public func add(_ subscriptions: Subscriptions) throws {
        try db.transaction {
            var folders: [String: Int64] = [:]
            for name in subscriptions.folders { folders[name] = try folderID(named: name) ?? createFolder(named: name) }
            for feed in subscriptions.feeds {
                let id = try addPodcast(feedURL: feed.feedURL, title: feed.title)
                if let folder = feed.folder.flatMap({ folders[$0] }), try podcast(id: id)?.folderID == nil {
                    try file([id], in: folder)
                }
            }
        }
    }

    func transaction<T>(_ body: () throws -> T) throws -> T { try db.transaction(body) }

    /// Episodes started or played.
    func episodesWithHistory() throws -> [Episode] {
        try db.query("SELECT * FROM episode WHERE position > 0 OR played_at IS NOT NULL").map(Self.episode)
    }

    /// Returns its id here. An episode already started or played keeps its own state.
    func restore(_ episode: Backup.SavedEpisode, podcastID: Int64) throws -> Int64 {
        try db.run("""
            INSERT INTO episode(podcast_id, guid, title, audio_url, duration, published_at, position, played_at)
            VALUES (?, ?, ?, ?, ?, ?, ?, ?)
            ON CONFLICT(podcast_id, guid) DO UPDATE SET position = excluded.position, played_at = excluded.played_at
            WHERE position = 0 AND played_at IS NULL
            """, [.int(podcastID), .text(episode.guid), .text(episode.title), .text(episode.audio.absoluteString),
                  real(episode.duration), real(episode.published?.timeIntervalSince1970), .double(max(0, episode.position)),
                  real(episode.played?.timeIntervalSince1970)])
        return try db.query("SELECT id FROM episode WHERE podcast_id = ? AND guid = ?",
                            [.int(podcastID), .text(episode.guid)])[0].int("id")!
    }

    public func podcast(id: Int64) throws -> Podcast? {
        try db.query("SELECT * FROM podcast WHERE id = ?", [.int(id)]).first.map(Self.podcast)
    }

    /// The subscriptions.
    public func podcasts() throws -> [Podcast] {
        try db.query("SELECT * FROM podcast WHERE subscribed = 1 ORDER BY position, id").map(Self.podcast)
    }

    func unsubscribedPodcasts() throws -> [Podcast] {
        try db.query("SELECT * FROM podcast WHERE subscribed = 0 ORDER BY id").map(Self.podcast)
    }

    /// Stores a fetched feed. Returns how many episodes were new. Listening
    /// state survives; the first occurrence of a repeated guid wins. New
    /// episodes of an auto-download podcast are queued; while it has none
    /// stored, when the whole back catalog is new, only the latest.
    @discardableResult
    public func apply(_ feed: ParsedFeed, to podcastID: Int64, validators: Validators, at now: Date) throws -> Int {
        try db.transaction {
            let autoDownload = try db.query("SELECT auto_download FROM podcast WHERE id = ?", [.int(podcastID)]).first?.int("auto_download") == 1
            // A backup restores episodes before the first fetch.
            let firstFetch = try db.query("""
                SELECT 1 FROM podcast WHERE id = ? AND last_refreshed_at IS NOT NULL
                    AND EXISTS (SELECT 1 FROM episode WHERE podcast_id = podcast.id)
                """, [.int(podcastID)]).isEmpty
            let latest = feed.episodes.max { ($0.publishedAt ?? .distantPast) < ($1.publishedAt ?? .distantPast) }?.guid
            try db.run("""
                UPDATE podcast SET title = ?, author = ?, summary = ?, artwork_url = ?,
                    etag = ?, last_modified = ?, last_refreshed_at = ? WHERE id = ?
                """, [.text(feed.title), text(feed.author), text(feed.summary), text(feed.artworkURL?.absoluteString),
                      text(validators.etag), text(validators.lastModified), .double(now.timeIntervalSince1970), .int(podcastID)])
            var seen = Set<String>()
            var added = 0
            for e in feed.episodes where seen.insert(e.guid).inserted {
                if try store(e, podcastID: podcastID, download: autoDownload && (!firstFetch || e.guid == latest)) { added += 1 }
            }
            return added
        }
    }

    /// Updates the episode, or adds it, queued if it's to `download`. Returns whether it was new.
    @discardableResult
    private func store(_ e: ParsedEpisode, podcastID: Int64, download: Bool) throws -> Bool {
        let transcripts = String(decoding: try JSONEncoder().encode(e.transcripts), as: UTF8.self)
        let fields: [SQLValue] = [
            .text(e.title), text(e.summary), .text(e.audioURL.absoluteString), real(e.duration),
            real(e.publishedAt?.timeIntervalSince1970), text(e.artworkURL?.absoluteString), .text(transcripts),
        ]
        try db.run("""
            UPDATE episode SET title = ?, summary = ?, audio_url = ?, duration = ?, published_at = ?,
                artwork_url = ?, transcripts = ? WHERE podcast_id = ? AND guid = ?
            """, fields + [.int(podcastID), .text(e.guid)])
        guard db.changes == 0 else { return false }
        try db.run("""
            INSERT INTO episode(title, summary, audio_url, duration, published_at, artwork_url, transcripts,
                podcast_id, guid, download_wanted) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
            """, fields + [.int(podcastID), .text(e.guid), .int(download ? 1 : 0)])
        return true
    }

    /// Records a refresh that found nothing new (HTTP 304).
    public func markRefreshed(podcastID: Int64, at now: Date) throws {
        try db.run("UPDATE podcast SET last_refreshed_at = ? WHERE id = ?", [.double(now.timeIntervalSince1970), .int(podcastID)])
    }

    /// Newest first; undated episodes last.
    public func episodes(podcastID: Int64) throws -> [Episode] {
        try db.query("""
            SELECT * FROM episode WHERE podcast_id = ?
            ORDER BY published_at IS NULL, published_at DESC, id
            """, [.int(podcastID)]).map(Self.episode)
    }

    public func episode(id: Int64) throws -> Episode? {
        try db.query("SELECT * FROM episode WHERE id = ?", [.int(id)]).first.map(Self.episode)
    }

    public func savePosition(_ position: TimeInterval, episodeID: Int64) throws {
        try db.run("UPDATE episode SET position = ? WHERE id = ?", [.double(position), .int(episodeID)])
    }

    /// Marking played rewinds, so a replay starts at the top; nil marks unplayed.
    public func setPlayed(at date: Date?, episodeID: Int64) throws {
        if let date {
            try db.run("UPDATE episode SET played_at = ?, position = 0 WHERE id = ?",
                       [.double(date.timeIntervalSince1970), .int(episodeID)])
        } else {
            try db.run("UPDATE episode SET played_at = NULL WHERE id = ?", [.int(episodeID)])
        }
    }

    /// Returns the podcast's downloaded files, which the caller deletes.
    @discardableResult
    public func remove(podcastID: Int64) throws -> [String] {
        try db.transaction {
            let files = try db.query("SELECT download_file FROM episode WHERE podcast_id = ? AND download_file IS NOT NULL",
                                     [.int(podcastID)]).compactMap { $0.string("download_file") }
            // SQLite may reuse episode IDs after a subscription is deleted.
            // Prune references in the same transaction as the deletion.
            var playlists = try mixedPlaylists()
            if !playlists.isEmpty {
                let ids = Set(try db.query("SELECT id FROM episode WHERE podcast_id = ?", [.int(podcastID)])
                    .compactMap { $0.int("id") })
                for index in playlists.indices {
                    playlists[index].items.removeAll { $0.episodeID.map(ids.contains) ?? false }
                }
                try storePlaylists(playlists)
            }
            try db.run("DELETE FROM podcast WHERE id = ?", [.int(podcastID)])
            return files
        }
    }

    // MARK: folders

    /// In the user's order; new folders go last.
    public func folders() throws -> [Folder] {
        try db.query("SELECT id, name FROM folder ORDER BY position, id").map {
            Folder(id: $0.int("id")!, name: $0.string("name")!)
        }
    }

    /// Names are trimmed, required, and unique ignoring case and Unicode form.
    @discardableResult
    public func createFolder(named name: String) throws -> Int64 {
        let name = try Self.folderName(name)
        let key = Self.folderKey(name)
        try uniqueName { try db.run("INSERT INTO folder(name, key, position) VALUES (?, ?, \(Self.last("folder")))", [.text(name), .text(key)]) }
        return try folderID(named: name)!
    }

    private func folderID(named name: String) throws -> Int64? {
        try db.query("SELECT id FROM folder WHERE key = ?", [.text(Self.folderKey(Self.folderName(name)))]).first?.int("id")
    }

    public func renameFolder(_ id: Int64, to name: String) throws {
        let name = try Self.folderName(name)
        try uniqueName {
            try db.run("UPDATE folder SET name = ?, key = ? WHERE id = ?", [.text(name), .text(Self.folderKey(name)), .int(id)])
        }
    }

    /// Its podcasts stay subscribed, unfiled: last, in the folder's order.
    public func deleteFolder(_ id: Int64) throws {
        try db.transaction {
            let members = try db.query("SELECT id FROM podcast WHERE folder_id = ?", [.int(id)]).map { $0.int("id")! }
            try file(members, in: nil)
            try db.run("DELETE FROM folder WHERE id = ?", [.int(id)])
        }
    }

    /// Nil unfiles.
    public func move(podcastID: Int64, to folderID: Int64?) throws {
        try move(podcastIDs: [podcastID], to: folderID)
    }

    /// They go last in their new list, keeping the order they had.
    public func move(podcastIDs: [Int64], to folderID: Int64?) throws {
        try db.transaction { try file(podcastIDs, in: folderID) }
    }

    private func file(_ podcastIDs: [Int64], in folderID: Int64?) throws {
        for id in try inOrder(podcastIDs, table: "podcast") {
            try db.run("UPDATE podcast SET folder_id = ?, position = \(Self.last("podcast")) WHERE id = ?",
                       [folderID.map(SQLValue.int) ?? .null, .int(id)])
        }
    }

    public func reorderFolders(_ ids: [Int64]) throws {
        try reorder(ids, table: "folder")
    }

    /// One list at a time: the folder's podcasts, or the unfiled ones. They
    /// trade positions among themselves, so other lists keep their order.
    public func reorderPodcasts(_ ids: [Int64]) throws {
        try reorder(ids, table: "podcast")
    }

    /// A one-time sort of one list, as a starting point for manual order.
    public func sortPodcastsAlphabetically(in folderID: Int64?) throws {
        try reorderPodcasts(podcasts().filter { $0.folderID == folderID }
            .sorted { Self.alphabetical($0.title, $1.title) }.map(\.id))
    }

    public func sortFoldersAlphabetically() throws {
        try reorderFolders(folders().sorted { Self.alphabetical($0.name, $1.name) }.map(\.id))
    }

    /// As Finder sorts: case, accents and numbers as a person reads them.
    public static func alphabetical(_ a: String, _ b: String) -> Bool {
        a.localizedStandardCompare(b) == .orderedAscending
    }

    /// Ids that are gone or repeated are skipped: a list can be stale.
    private func reorder(_ ids: [Int64], table: String) throws {
        try db.transaction {
            let rows = try db.query("SELECT id, position FROM \(table) WHERE id IN (\(Self.list(ids))) ORDER BY position",
                                    ids.map(SQLValue.int))
            let known = Set(rows.map { $0.int("id")! })
            var seen = Set<Int64>()
            let order = ids.filter { known.contains($0) && seen.insert($0).inserted }
            for (id, slot) in zip(order, rows.map { $0.int("position")! }) {
                try db.run("UPDATE \(table) SET position = ? WHERE id = ?", [.int(slot), .int(id)])
            }
        }
    }

    private func inOrder(_ ids: [Int64], table: String) throws -> [Int64] {
        try db.query("SELECT id FROM \(table) WHERE id IN (\(Self.list(ids))) ORDER BY position", ids.map(SQLValue.int))
            .map { $0.int("id")! }
    }

    private static func list(_ ids: [Int64]) -> String { ids.map { _ in "?" }.joined(separator: ", ") }

    private static func last(_ table: String) -> String { "(SELECT COALESCE(MAX(position), 0) + 1 FROM \(table))" }

    /// Another folder already has this name, as uniqueness compares names.
    public func isFolderNameTaken(_ name: String, except id: Int64? = nil) throws -> Bool {
        guard let name = try? Self.folderName(name) else { return false }
        return try !db.query("SELECT 1 FROM folder WHERE key = ? AND id IS NOT ?",
                             [.text(Self.folderKey(name)), id.map(SQLValue.int) ?? .null]).isEmpty
    }

    private static func folderName(_ raw: String) throws -> String {
        let name = raw.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !name.isEmpty else { throw FolderError.emptyName }
        return name
    }

    /// Names that look alike share a key: case folded, canonically composed.
    private static func folderKey(_ name: String) -> String {
        name.folding(options: .caseInsensitive, locale: nil).precomposedStringWithCanonicalMapping
    }

    private func uniqueName(_ write: () throws -> Void) throws {
        do {
            try write()
        } catch let error as DatabaseError where error.isConstraintViolation {
            throw FolderError.nameTaken
        }
    }

    // MARK: downloads

    public func setAutoDownload(_ on: Bool, podcastID: Int64) throws {
        try db.run("UPDATE podcast SET auto_download = ? WHERE id = ?", [.int(on ? 1 : 0), .int(podcastID)])
    }

    /// Nil follows Settings.
    public func setAutoTranscribes(_ on: Bool?, podcastID: Int64) throws {
        try db.run("UPDATE podcast SET auto_transcribe = ? WHERE id = ?", [on.map { .int($0 ? 1 : 0) } ?? .null, .int(podcastID)])
    }

    /// Nil follows Settings.
    public func setDeletesPlayed(_ on: Bool?, podcastID: Int64) throws {
        try db.run("UPDATE podcast SET delete_played = ? WHERE id = ?", [on.map { .int($0 ? 1 : 0) } ?? .null, .int(podcastID)])
    }

    public func setRandomPastel(_ preference: PodcastPastelPreference, podcastID: Int64) throws {
        try db.run("UPDATE podcast SET random_pastel = ? WHERE id = ?", [.int(preference.rawValue), .int(podcastID)])
    }

    /// Nil follows the default speed.
    public func setSpeed(_ speed: Float?, podcastID: Int64) throws {
        try db.run("UPDATE podcast SET speed = ? WHERE id = ?", [real(speed.map(Double.init)), .int(podcastID)])
    }

    /// A user request turns a cache into one of the user's downloads. One
    /// `ifRoom` is dropped at the storage cap rather than replacing another.
    public func requestDownload(episodeID: Int64, cache: Bool = false, ifRoom: Bool = false) throws {
        try db.run("UPDATE episode SET download_wanted = 1, download_cache = ?, download_if_room = ? WHERE id = ?",
                   [.int(cache ? 1 : 0), .int(ifRoom ? 1 : 0), .int(episodeID)])
    }

    /// Requested `ifRoom` and not yet downloaded, newest first.
    func pendingIfRoom() throws -> [Int64] {
        try db.query("""
            SELECT id FROM episode WHERE download_if_room = 1 AND download_file IS NULL
            ORDER BY published_at IS NULL, published_at DESC, id
            """).compactMap { $0.int("id") }
    }

    public func caches() throws -> [Int64] {
        try db.query("SELECT id FROM episode WHERE download_cache = 1").compactMap { $0.int("id") }
    }

    /// Requested and not yet downloaded, newest first.
    public func pendingDownloads() throws -> [Episode] {
        try db.query("""
            SELECT * FROM episode WHERE download_wanted = 1 AND download_file IS NULL
            ORDER BY published_at IS NULL, published_at DESC, id
            """).map(Self.episode)
    }

    public func recordDownload(episodeID: Int64, file: String, bytes: Int64, at date: Date) throws {
        try db.run("UPDATE episode SET download_file = ?, download_bytes = ?, downloaded_at = ? WHERE id = ?",
                   [.text(file), .int(bytes), .double(date.timeIntervalSince1970), .int(episodeID)])
    }

    /// Forgets the download and the request for it, so nothing fetches it
    /// again, and the transcript too where Settings says so, unless
    /// `keepingTranscript`: a file found missing wasn't deleted by the user.
    /// Returns the file, if there was one, for the caller to delete.
    @discardableResult
    public func removeDownload(episodeID: Int64, keepingTranscript: Bool = false) throws -> String? {
        try db.transaction {
            let file = try db.query("SELECT download_file FROM episode WHERE id = ?", [.int(episodeID)]).first?.string("download_file")
            try db.run("""
                UPDATE episode SET download_wanted = 0, download_cache = 0, download_if_room = 0,
                    download_file = NULL, download_bytes = NULL, downloaded_at = NULL
                WHERE id = ?
                """, [.int(episodeID)])
            if file != nil, !keepingTranscript, try deletesTranscriptsWithDownloads() {
                try db.run("DELETE FROM transcript WHERE episode_id = ?", [.int(episodeID)])
            }
            return file
        }
    }

    /// Most recently downloaded first.
    public func downloads() throws -> [Episode] {
        try db.query("SELECT * FROM episode WHERE download_file IS NOT NULL ORDER BY downloaded_at DESC, id")
            .map(Self.episode)
    }

    /// Bytes of downloads to keep; nil is unlimited.
    public func storageCap() throws -> Int64? { try setting(.storageCap).flatMap(Int64.init) }
    public func setStorageCap(_ bytes: Int64?) throws { try setSetting(.storageCap, to: bytes.map(String.init)) }

    public func randomPastelDefault() throws -> Bool { try flag(.randomPastelDefault) }
    public func setRandomPastelDefault(_ on: Bool) throws { try setFlag(.randomPastelDefault, on) }

    /// Whether a podcast added from now on starts with auto-download on.
    public func autoDownloadsNewPodcasts() throws -> Bool { try flag(.autoDownloadNew) }
    public func setAutoDownloadsNewPodcasts(_ on: Bool) throws { try setFlag(.autoDownloadNew, on) }

    /// Whether `Downloads` deletes an episode's file once it's played.
    public func deletesPlayedDownloads() throws -> Bool { try flag(.deletePlayed) }
    public func setDeletesPlayedDownloads(_ on: Bool) throws { try setFlag(.deletePlayed, on) }

    /// Whether deleting a download deletes the episode's stored transcript too.
    public func deletesTranscriptsWithDownloads() throws -> Bool { try flag(.transcriptsWithDownloads) }
    public func setDeletesTranscriptsWithDownloads(_ on: Bool) throws { try setFlag(.transcriptsWithDownloads, on) }

    /// Whether a download with no transcript is transcribed on the device.
    public func autoTranscribesDownloads() throws -> Bool { try flag(.autoTranscribe) }
    public func setAutoTranscribesDownloads(_ on: Bool) throws { try setFlag(.autoTranscribe, on) }

    /// Steps' bars play notes when touched.
    public func thumbPiano() throws -> Bool { try flag(.thumbPiano) }
    public func setThumbPiano(_ on: Bool) throws { try setFlag(.thumbPiano, on) }

    /// C major until chosen.
    public func pianoTuning() throws -> PianoTuning {
        PianoTuning(key: try setting(.pianoKey).flatMap(Int.init) ?? 0,
                    scale: try setting(.pianoScale).flatMap(PianoTuning.Scale.init(rawValue:)) ?? .major)
    }

    public func setPianoTuning(_ tuning: PianoTuning) throws {
        try setSetting(.pianoKey, to: String(tuning.key))
        try setSetting(.pianoScale, to: tuning.scale.rawValue)
    }

    /// Balafon until chosen.
    public func pianoTimbre() throws -> PluckSynth.Timbre {
        try setting(.pianoTimbre).flatMap(PluckSynth.Timbre.init(rawValue:)) ?? .balafon
    }

    public func setPianoTimbre(_ timbre: PluckSynth.Timbre) throws { try setSetting(.pianoTimbre, to: timbre.rawValue) }


    private func flag(_ key: SettingKey) throws -> Bool { try setting(key) == "1" }
    private func setFlag(_ key: SettingKey, _ on: Bool) throws { try setSetting(key, to: on ? "1" : nil) }

    // MARK: settings

    public func setting(_ key: SettingKey) throws -> String? {
        let row = try db.query("SELECT value FROM setting WHERE key = ?", [.text(key.rawValue)]).first
        // Before 1.0.10 the storage cap was stored as an integer.
        return row?.string("value") ?? row?.int("value").map(String.init)
    }

    func nowPlayingID() throws -> Int64? { try setting(.nowPlaying).flatMap(Int64.init) }

    func upNext() throws -> [PlayableItem] {
        guard let saved = try setting(.upNext) else { return [] }
        // Earlier versions stored comma-separated episode IDs.
        return (try? JSONDecoder().decode([PlayableItem].self, from: Data(saved.utf8)))
            ?? saved.split(separator: ",").compactMap { Int64($0).map(PlayableItem.episode) }
    }

    func setUpNext(_ items: [PlayableItem]) throws {
        try setSetting(.upNext, to: items.isEmpty ? nil : String(decoding: JSONEncoder().encode(items), as: UTF8.self))
    }

    /// Nil removes it.
    public func setSetting(_ key: SettingKey, to value: String?) throws {
        if let value {
            try db.run("INSERT INTO setting(key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value",
                       [.text(key.rawValue), .text(value)])
        } else {
            try db.run("DELETE FROM setting WHERE key = ?", [.text(key.rawValue)])
        }
    }

    // MARK: transcripts

    /// Replaces whatever the episode had, except that an on-device
    /// transcript never replaces the publisher's.
    public func saveTranscript(_ cues: [Cue], episodeID: Int64, source: TranscriptSource) throws {
        try db.transaction {
            if source == .onDevice, try transcriptSource(episodeID: episodeID) == .publisher { return }
            try db.run("DELETE FROM transcript WHERE episode_id = ?", [.int(episodeID)])
            try db.run("INSERT INTO transcript(episode_id, source) VALUES (?, ?)", [.int(episodeID), .text(source.rawValue)])
            for cue in cues {
                try db.run("INSERT INTO cue(episode_id, start, end, speaker, text) VALUES (?, ?, ?, ?, ?)",
                           [.int(episodeID), .double(cue.start), .double(cue.end), text(cue.speaker), .text(cue.text)])
            }
        }
    }

    public func transcript(episodeID: Int64) throws -> Transcript? {
        try db.transaction {
            guard let source = try transcriptSource(episodeID: episodeID) else { return nil }
            let cues = try db.query("SELECT * FROM cue WHERE episode_id = ? ORDER BY start, id", [.int(episodeID)]).map {
                Cue(start: $0.double("start")!, end: $0.double("end")!, text: $0.string("text")!, speaker: $0.string("speaker"))
            }
            return Transcript(episodeID: episodeID, source: source, cues: cues)
        }
    }

    public func transcriptSource(episodeID: Int64) throws -> TranscriptSource? {
        try db.query("SELECT source FROM transcript WHERE episode_id = ?", [.int(episodeID)]).first?
            .string("source").flatMap(TranscriptSource.init)
    }

    /// Every word must appear, the last as a prefix once it has three
    /// characters, so results narrow as someone types without a two-letter
    /// prefix ranking half the index. Best matches first.
    public func searchTranscripts(_ query: String, limit: Int = 50) throws -> [TranscriptHit] {
        guard let match = Self.matchExpression(query) else { return [] }
        return try db.query("""
            SELECT cue.episode_id, episode.podcast_id, episode.title AS episode_title, podcast.title AS podcast_title,
                   cue.start, cue.text
            FROM cue_text JOIN cue ON cue.id = cue_text.rowid
            JOIN episode ON episode.id = cue.episode_id JOIN podcast ON podcast.id = episode.podcast_id
            WHERE cue_text MATCH ? ORDER BY rank LIMIT ?
            """, [.text(match), .int(Int64(limit))]).map {
            TranscriptHit(episodeID: $0.int("episode_id")!, podcastID: $0.int("podcast_id")!,
                          episodeTitle: $0.string("episode_title")!, podcastTitle: $0.string("podcast_title")!,
                          start: $0.double("start")!, text: $0.string("text")!)
        }
    }

    /// The same matching as `searchTranscripts`, grouped by episode so a
    /// common word can't fill the results from one episode. Episodes with
    /// more matching lines come first, then the one with the better best line.
    public func searchEpisodes(_ query: String, podcastID: Int64? = nil, limit: Int = 25, lines: Int = 2) throws -> [EpisodeMatches] {
        guard let match = Self.matchExpression(query) else { return [] }
        let rows = try db.query("""
            WITH hit AS (
                SELECT cue.episode_id, cue.start, cue.text, cue_text.rank AS score
                FROM cue_text JOIN cue ON cue.id = cue_text.rowid
                WHERE cue_text MATCH ?
            ), ranked AS (
                SELECT *, ROW_NUMBER() OVER (PARTITION BY episode_id ORDER BY score, start) AS n,
                       COUNT(*) OVER (PARTITION BY episode_id) AS hits,
                       MIN(score) OVER (PARTITION BY episode_id) AS best
                FROM hit
            )
            SELECT ranked.*, episode.podcast_id, episode.title AS episode_title, podcast.title AS podcast_title
            FROM ranked JOIN episode ON episode.id = ranked.episode_id JOIN podcast ON podcast.id = episode.podcast_id
            WHERE n <= ? AND (? IS NULL OR episode.podcast_id = ?)
            ORDER BY hits DESC, best, episode_id, n
            """, [.text(match), .int(Int64(lines)), podcastID.map(SQLValue.int) ?? .null, podcastID.map(SQLValue.int) ?? .null])
        var found: [EpisodeMatches] = []
        for row in rows {
            let hit = TranscriptHit(episodeID: row.int("episode_id")!, podcastID: row.int("podcast_id")!,
                                    episodeTitle: row.string("episode_title")!, podcastTitle: row.string("podcast_title")!,
                                    start: row.double("start")!, text: row.string("text")!)
            if found.last?.episodeID == hit.episodeID {
                found[found.count - 1].lines.append(hit)
            } else {
                guard found.count < limit else { break }
                found.append(EpisodeMatches(episodeID: hit.episodeID, podcastID: hit.podcastID, episodeTitle: hit.episodeTitle,
                                            podcastTitle: hit.podcastTitle, count: Int(row.int("hits")!), lines: [hit]))
            }
        }
        return found
    }

    /// Letters and digits only, each word quoted, so FTS5 syntax in a query
    /// is only text. Nil when nothing searchable is left.
    static func matchExpression(_ query: String) -> String? {
        let words = String(query.map { $0.isLetter || $0.isNumber ? $0 : " " }).split(separator: " ")
        guard let last = words.last else { return nil }
        return words.map { "\"\($0)\"" }.joined(separator: " ") + (last.count >= 3 ? "*" : "")
    }

    // MARK: rows

    private func text(_ s: String?) -> SQLValue { s.map(SQLValue.text) ?? .null }
    private func real(_ d: Double?) -> SQLValue { d.map(SQLValue.double) ?? .null }

    private static func date(_ row: Row, _ column: String) -> Date? {
        row.double(column).map(Date.init(timeIntervalSince1970:))
    }

    private static func podcast(_ row: Row) -> Podcast {
        Podcast(
            id: row.int("id")!,
            feedURL: URL(string: row.string("feed_url")!)!,
            title: row.string("title")!,
            author: row.string("author"),
            summary: row.string("summary"),
            artworkURL: row.string("artwork_url").flatMap(URL.init(string:)),
            validators: Validators(etag: row.string("etag"), lastModified: row.string("last_modified")),
            lastRefreshedAt: date(row, "last_refreshed_at"),
            autoDownload: row.int("auto_download") == 1,
            folderID: row.int("folder_id"),
            deletesPlayed: row.int("delete_played").map { $0 == 1 },
            speed: row.double("speed").map(Float.init),
            randomPastel: row.int("random_pastel").flatMap(PodcastPastelPreference.init(rawValue:)) ?? .followDefault,
            autoTranscribes: row.int("auto_transcribe").map { $0 == 1 },
            isSubscribed: row.int("subscribed") == 1
        )
    }

    private static func episode(_ row: Row) -> Episode {
        let transcripts = row.string("transcripts").flatMap {
            try? JSONDecoder().decode([TranscriptLink].self, from: Data($0.utf8))
        }
        return Episode(
            id: row.int("id")!,
            podcastID: row.int("podcast_id")!,
            guid: row.string("guid")!,
            title: row.string("title")!,
            summary: row.string("summary"),
            audioURL: URL(string: row.string("audio_url")!)!,
            duration: row.double("duration"),
            publishedAt: date(row, "published_at"),
            artworkURL: row.string("artwork_url").flatMap(URL.init(string:)),
            transcripts: transcripts ?? [],
            position: row.double("position") ?? 0,
            playedAt: date(row, "played_at"),
            wantsDownload: row.int("download_wanted") == 1,
            download: row.string("download_file").map {
                DownloadRecord(file: $0, bytes: row.int("download_bytes") ?? 0,
                               downloadedAt: date(row, "downloaded_at") ?? Date(timeIntervalSince1970: 0))
            },
            downloadIsCache: row.int("download_cache") == 1
        )
    }
}

/// A local playlist is independent of the device's read-only Music playlists.
public struct MixedPlaylist: Codable, Equatable, Identifiable, Sendable {
    public let id: UUID
    public var name: String
    public var items: [PlayableItem]

    public init(name: String, items: [PlayableItem]) {
        id = UUID()
        self.name = name
        self.items = items
    }

    public var containsSongs: Bool {
        items.contains {
            if case .song = $0 { return true }
            return false
        }
    }

    /// Match Up Next's one-entry-per-episode rule. Songs and sounds can repeat.
    public mutating func append(_ additions: [PlayableItem]) {
        var episodes = Set(items.compactMap(\.episodeID))
        for item in additions {
            if let id = item.episodeID {
                if episodes.insert(id).inserted { items.append(.episode(id)) }
            } else {
                items.append(item)
            }
        }
    }
}

public enum PlaylistError: LocalizedError {
    case emptyName, nameTaken, noItems, missingEpisode

    public var errorDescription: String? {
        switch self {
        case .emptyName: "Enter a playlist name."
        case .nameTaken: "A playlist already has that name."
        case .noItems: "Add at least one item to the playlist."
        case .missingEpisode: "An episode was removed. Reopen the playlist and try again."
        }
    }
}

extension Library {
    public func mixedPlaylists() throws -> [MixedPlaylist] {
        guard let raw = try setting(.mixedPlaylists) else { return [] }
        return try JSONDecoder().decode([MixedPlaylist].self, from: Data(raw.utf8))
    }

    private func storePlaylists(_ lists: [MixedPlaylist]) throws {
        let data = try JSONEncoder().encode(lists)
        try setSetting(.mixedPlaylists, to: lists.isEmpty ? nil : String(decoding: data, as: UTF8.self))
    }

    public func savePlaylist(_ draft: MixedPlaylist) throws {
        var list = draft
        list.name = list.name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !list.name.isEmpty else { throw PlaylistError.emptyName }
        guard !list.items.isEmpty else { throw PlaylistError.noItems }
        list.items = []
        list.append(draft.items)
        try db.transaction {
            var lists = try mixedPlaylists().filter { $0.id != list.id }
            guard !lists.contains(where: { $0.name.localizedCaseInsensitiveCompare(list.name) == .orderedSame }) else {
                throw PlaylistError.nameTaken
            }
            for id in list.items.compactMap(\.episodeID) {
                guard try episode(id: id) != nil else { throw PlaylistError.missingEpisode }
            }
            lists.append(list)
            try storePlaylists(lists.sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending })
        }
    }

    public func deletePlaylist(id: UUID) throws {
        try db.transaction { try storePlaylists(mixedPlaylists().filter { $0.id != id }) }
    }
}
