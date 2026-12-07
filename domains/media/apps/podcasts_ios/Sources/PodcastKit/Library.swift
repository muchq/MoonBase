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
    ]

    public init(database: Database) throws {
        db = database
        try db.migrate(Self.migrations)
    }

    @discardableResult
    public func addPodcast(feedURL: URL, title: String?) throws -> Int64 {
        let name = title ?? feedURL.host ?? feedURL.absoluteString
        try db.run("INSERT INTO podcast(feed_url, title) VALUES (?, ?) ON CONFLICT(feed_url) DO NOTHING",
                   [.text(feedURL.absoluteString), .text(name)])
        return try db.query("SELECT id FROM podcast WHERE feed_url = ?", [.text(feedURL.absoluteString)])[0].int("id")!
    }

    public func podcast(id: Int64) throws -> Podcast? {
        try db.query("SELECT * FROM podcast WHERE id = ?", [.int(id)]).first.map(Self.podcast)
    }

    public func podcasts() throws -> [Podcast] {
        try db.query("SELECT * FROM podcast ORDER BY title COLLATE NOCASE, id").map(Self.podcast)
    }

    /// Stores a fetched feed. Returns how many episodes were new. Listening
    /// state survives; the first occurrence of a repeated guid wins.
    @discardableResult
    public func apply(_ feed: ParsedFeed, to podcastID: Int64, validators: Validators, at now: Date) throws -> Int {
        try db.transaction {
            try db.run("""
                UPDATE podcast SET title = ?, author = ?, summary = ?, artwork_url = ?,
                    etag = ?, last_modified = ?, last_refreshed_at = ? WHERE id = ?
                """, [.text(feed.title), text(feed.author), text(feed.summary), text(feed.artworkURL?.absoluteString),
                      text(validators.etag), text(validators.lastModified), .double(now.timeIntervalSince1970), .int(podcastID)])
            var seen = Set<String>()
            var added = 0
            for e in feed.episodes where seen.insert(e.guid).inserted {
                let transcripts = String(decoding: try JSONEncoder().encode(e.transcripts), as: UTF8.self)
                let fields: [SQLValue] = [
                    .text(e.title), text(e.summary), .text(e.audioURL.absoluteString), real(e.duration),
                    real(e.publishedAt?.timeIntervalSince1970), text(e.artworkURL?.absoluteString), .text(transcripts),
                ]
                try db.run("""
                    UPDATE episode SET title = ?, summary = ?, audio_url = ?, duration = ?, published_at = ?,
                        artwork_url = ?, transcripts = ? WHERE podcast_id = ? AND guid = ?
                    """, fields + [.int(podcastID), .text(e.guid)])
                if db.changes == 0 {
                    try db.run("""
                        INSERT INTO episode(title, summary, audio_url, duration, published_at, artwork_url, transcripts,
                            podcast_id, guid) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)
                        """, fields + [.int(podcastID), .text(e.guid)])
                    added += 1
                }
            }
            return added
        }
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

    public func remove(podcastID: Int64) throws {
        try db.run("DELETE FROM podcast WHERE id = ?", [.int(podcastID)])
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
            lastRefreshedAt: date(row, "last_refreshed_at")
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
            playedAt: date(row, "played_at")
        )
    }
}
