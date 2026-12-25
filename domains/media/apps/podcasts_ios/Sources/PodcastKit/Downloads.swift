import Foundation
import Observation

/// Which downloads to delete to get back under a storage cap: played ones
/// first, then the oldest. Kept episodes stay even if the cap can't be met.
public enum StoragePolicy {
    public static func evictions(_ downloads: [Episode], cap: Int64, keeping: Set<Int64>) -> [Int64] {
        var total = downloads.reduce(0) { $0 + ($1.download?.bytes ?? 0) }
        let candidates = downloads
            .filter { $0.download != nil && !keeping.contains($0.id) }
            .sorted { ($0.isPlayed ? 0 : 1, $0.download!.downloadedAt) < ($1.isPlayed ? 0 : 1, $1.download!.downloadedAt) }
        var evicted: [Int64] = []
        for episode in candidates where total > cap {
            total -= episode.download!.bytes
            evicted.append(episode.id)
        }
        return evicted
    }
}

/// Moves bytes for `Downloads`; on iOS, a background `URLSession`. Called on
/// the main actor. A finished transfer is handed over as a file outside the
/// downloads directory, through `Downloads.didFinish`.
@MainActor
public protocol DownloadTransport: AnyObject {
    func start(_ episodeID: Int64, from url: URL)
    func cancel(_ episodeID: Int64)
    /// Transfers the transport holds, including ones from before a relaunch
    /// and ones finished but not yet handed over.
    func activeIDs() async -> Set<Int64>
}

/// Downloaded episodes: requests live in the library, so they survive a
/// relaunch; files live in `directory`, named by episode id.
@MainActor
@Observable
public final class Downloads {
    /// In flight, as the whole percent a badge shows.
    public private(set) var progress: [Int64: Int] = [:]
    public private(set) var failures: [Int64: String] = [:]
    /// Bumped by every write to the library's download state; views that
    /// query the library read it.
    public private(set) var changes = 0
    /// Never evicted for space, e.g. the episode that is playing.
    @ObservationIgnored public var protected: () -> Set<Int64> = { [] }
    /// The episode in the player, if any.
    @ObservationIgnored public var playing: () -> Int64? = { nil }
    /// A download landed, e.g. for the playing episode to switch to it.
    @ObservationIgnored public var finished: (Int64) -> Void = { _ in }

    @ObservationIgnored private let library: Library
    @ObservationIgnored private let transport: DownloadTransport
    @ObservationIgnored private let directory: URL
    @ObservationIgnored private let now: () -> Date
    /// Not stored: `playableURL` reads it off the main actor.
    nonisolated private var files: FileManager { .default }

    public init(library: Library, transport: DownloadTransport, directory: URL, now: @escaping () -> Date = Date.init) throws {
        self.library = library
        self.transport = transport
        self.directory = directory
        self.now = now
        try files.createDirectory(at: directory, withIntermediateDirectories: true)
    }

    /// Keeps a cache of it as it is, landed or in flight, unless it failed.
    public func download(_ episode: Episode) throws { try download(episode, ifRoom: false) }

    private func download(_ episode: Episode, ifRoom: Bool) throws {
        let stored = try library.episode(id: episode.id)
        let cached = stored?.downloadIsCache == true
        if ifRoom, cached, let landed = stored?.download, try !hasRoom(for: landed.bytes) { return }
        try library.requestDownload(episodeID: episode.id, ifRoom: ifRoom)
        changes += 1
        if cached, let landed = stored?.download {
            // Kept as of now, as if it had just landed.
            try library.recordDownload(episodeID: episode.id, file: landed.file, bytes: landed.bytes, at: now())
            try cleanUp()
            finished(episode.id)
            return
        }
        guard !cached || failures[episode.id] != nil else { return }
        start(episode)
    }

    /// A show's unplayed episodes that aren't kept or on their way, failed
    /// ones included, newest first.
    public func unplayedNotKept(podcastID: Int64) throws -> [Episode] {
        try library.episodes(podcastID: podcastID).filter {
            !$0.isPlayed && ($0.downloadIsCache || !$0.wantsDownload || failures[$0.id] != nil)
        }
    }

    /// Stops at the storage cap, replacing only played downloads.
    public func downloadUnplayed(podcastID: Int64) throws {
        // One commit: a long back catalog would hold up the main thread with one each.
        try library.transaction {
            for episode in try unplayedNotKept(podcastID: podcastID) { try download(episode, ifRoom: true) }
        }
    }

    /// Fetches the playing episode, so a flaky stream can move onto the
    /// file, unless it's wanted already. Drops any other cache: one goes
    /// when another episode plays, or once it's played.
    public func cache(_ episode: Episode) throws {
        for id in try library.caches() where id != episode.id { try delete(id) }
        guard !episode.wantsDownload else { return }
        try library.requestDownload(episodeID: episode.id, cache: true)
        changes += 1
        start(episode)
    }

    private func start(_ episode: Episode) {
        failures[episode.id] = nil
        progress[episode.id] = 0
        transport.start(episode.id, from: episode.audioURL)
    }

    /// Cancels or deletes, and forgets the request.
    public func delete(_ episodeID: Int64) throws {
        transport.cancel(episodeID)
        progress[episodeID] = nil
        failures[episodeID] = nil
        if let file = try library.removeDownload(episodeID: episodeID) { removeFile(file) }
        changes += 1
    }

    /// Unsubscribes, deleting the podcast's downloads.
    public func removePodcast(_ podcastID: Int64) throws {
        for episode in try library.episodes(podcastID: podcastID) {
            // Before the first sync after a relaunch, progress is empty.
            if episode.wantsDownload || progress[episode.id] != nil { transport.cancel(episode.id) }
            progress[episode.id] = nil
            failures[episode.id] = nil
        }
        try library.remove(podcastID: podcastID).forEach(removeFile)
        changes += 1
    }

    /// The local file when there is one, else the stream. Nonisolated: the
    /// player resolves through it.
    nonisolated public func playableURL(for episode: Episode) -> URL {
        guard let download = episode.download else { return episode.audioURL }
        let file = directory.appendingPathComponent(download.file)
        return files.fileExists(atPath: file.path) ? file : episode.audioURL
    }

    /// The user's downloads, most recent first; caches aren't theirs.
    public func kept() throws -> [Episode] { try library.downloads().filter { !$0.downloadIsCache } }

    /// The user's requests not yet downloaded, newest first.
    public func waiting() throws -> [Episode] { try library.pendingDownloads().filter { !$0.downloadIsCache } }

    /// Downloaded, downloading or waiting to, as the user asked.
    public func isKept(_ episode: Episode) -> Bool {
        !episode.downloadIsCache && (episode.wantsDownload || episode.download != nil || progress[episode.id] != nil)
    }

    public func totalBytes() throws -> Int64 {
        try kept().reduce(0) { $0 + ($1.download?.bytes ?? 0) }
    }

    /// Reconciles the library, the directory and the transport, after a
    /// launch or a refresh: forgets downloads whose file is gone, deletes
    /// files nothing records, starts pending requests and cancels the rest.
    public func sync() async throws {
        defer { changes += 1 }
        var kept = Set<String>()
        for episode in try library.downloads() {
            guard let file = episode.download?.file else { continue }
            if files.fileExists(atPath: directory.appendingPathComponent(file).path) {
                kept.insert(file)
            } else {
                try library.removeDownload(episodeID: episode.id, keepingTranscript: true)
            }
        }
        for name in try files.contentsOfDirectory(atPath: directory.path) where !kept.contains(name) {
            removeFile(name)
        }
        // Callbacks and taps can run while this waits, so the library is
        // read after it; an id with progress was started meanwhile.
        let active = await transport.activeIDs()
        let pending = try library.pendingDownloads()
        for episode in pending where progress[episode.id] == nil {
            progress[episode.id] = 0
            failures[episode.id] = nil
            if !active.contains(episode.id) { transport.start(episode.id, from: episode.audioURL) }
        }
        let wanted = Set(pending.map(\.id))
        for id in active where !wanted.contains(id) {
            transport.cancel(id)
        }
        // What was protected, e.g. the episode that was playing, may not be now.
        try enforcePolicy(keeping: protected())
    }

    /// Writes only when the whole percent changes: each write redraws every
    /// row that reads progress. The nudge makes 0.29, which is 28.999… times
    /// 100, read 29; nothing shows 100% before it is done.
    public func didProgress(_ episodeID: Int64, fraction: Double) {
        let shown = Int((fraction * 100 + 1e-9).rounded(.down))
        guard let old = progress[episodeID], old != shown else { return }
        progress[episodeID] = shown
    }

    /// With `retry`, the request stays and the next sync retries it;
    /// without, it is dropped until the user asks again. A failure reported
    /// after the file was recorded, e.g. from eviction, is not the download's.
    public func didFail(_ episodeID: Int64, message: String, retry: Bool = true) {
        progress[episodeID] = nil
        guard (try? library.episode(id: episodeID))??.download == nil else { return }
        failures[episodeID] = message
        if !retry {
            _ = try? library.removeDownload(episodeID: episodeID)
            changes += 1
        }
    }

    /// Takes ownership of `file`. A transfer that finishes after its request
    /// was deleted, or after another already finished, is discarded.
    public func didFinish(_ episodeID: Int64, file: URL) throws {
        progress[episodeID] = nil
        failures[episodeID] = nil
        defer { try? files.removeItem(at: file) }
        guard let episode = try library.episode(id: episodeID), episode.wantsDownload, episode.download == nil else { return }
        let waiting = try library.pendingIfRoom()
        if waiting.contains(episodeID), try !hasRoom(for: size(file)) {
            // Newer ones may be smaller, and are still coming.
            let playing = playing()
            try library.transaction {
                for id in waiting.drop(while: { $0 != episodeID }) {
                    if id == playing { try library.requestDownload(episodeID: id, cache: true) } else { try delete(id) }
                }
            }
            guard episodeID == playing else { return }
        }
        let name = "\(episodeID).\(Self.fileExtension(of: episode.audioURL))"
        let destination = directory.appendingPathComponent(name)
        try? files.removeItem(at: destination)
        try files.moveItem(at: file, to: destination)
        try library.recordDownload(episodeID: episodeID, file: name, bytes: size(destination), at: now())
        changes += 1
        finished(episodeID)
        try enforcePolicy(keeping: protected().union([episodeID]))
    }

    /// Under the cap without removing anything unplayed or protected.
    private func hasRoom(for bytes: Int64) throws -> Bool {
        guard let cap = try library.storageCap() else { return true }
        let protected = protected()
        let staying = try kept().filter { !$0.isPlayed || protected.contains($0.id) }
        return staying.reduce(bytes) { $0 + ($1.download?.bytes ?? 0) } <= cap
    }

    private func size(_ file: URL) throws -> Int64 {
        (try files.attributesOfItem(atPath: file.path)[.size] as? NSNumber)?.int64Value ?? 0
    }

    /// Nil is unlimited. A lower cap applies at once.
    public func setStorageCap(_ bytes: Int64?) throws {
        defer { changes += 1 }
        try library.setStorageCap(bytes)
        try cleanUp()
    }

    /// Turning it on deletes what's already played, except `protected`.
    public func setDeletesPlayed(_ on: Bool) throws {
        defer { changes += 1 }
        try library.setDeletesPlayedDownloads(on)
        try cleanUp()
    }

    /// For one show; nil follows Settings. Always deletes what it's already played.
    public func setDeletesPlayed(_ on: Bool?, podcastID: Int64) throws {
        defer { changes += 1 }
        try library.setDeletesPlayed(on, podcastID: podcastID)
        try cleanUp()
    }

    /// Applies the delete-after-played setting and the cap, e.g. after an
    /// episode is played or stops being `protected`.
    public func cleanUp() throws {
        try enforcePolicy(keeping: protected())
    }

    private func enforcePolicy(keeping: Set<Int64>) throws {
        let global = try library.deletesPlayedDownloads()
        var shows: [Int64: Bool?] = [:]
        for episode in try library.downloads() where !keeping.contains(episode.id) {
            guard let played = episode.playedAt, let downloaded = episode.download?.downloadedAt else { continue }
            if shows[episode.podcastID] == nil { shows[episode.podcastID] = try library.podcast(id: episode.podcastID)?.deletesPlayed }
            let deletesPlayed = shows[episode.podcastID].flatMap { $0 } ?? global
            // Downloading an episode already played is asking to keep it.
            guard episode.downloadIsCache || (deletesPlayed && played >= downloaded) else { continue }
            if let file = try library.removeDownload(episodeID: episode.id) { removeFile(file) }
            changes += 1
        }
        guard let cap = try library.storageCap() else { return }
        // A cache neither counts toward the cap nor goes for it.
        for id in StoragePolicy.evictions(try kept(), cap: cap, keeping: keeping) {
            if let file = try library.removeDownload(episodeID: id) { removeFile(file) }
            changes += 1
        }
    }

    private func removeFile(_ name: String) {
        try? files.removeItem(at: directory.appendingPathComponent(name))
    }

    /// AVPlayer picks a local file's decoder by its extension; feeds often
    /// serve audio from extensionless URLs.
    static func fileExtension(of url: URL) -> String {
        let ext = url.pathExtension.lowercased()
        return (1...5).contains(ext.count) && ext.allSatisfy { $0.isLetter || $0.isNumber } ? ext : "mp3"
    }
}

/// Pairs iOS's background-session completion handler with the session's
/// "events finished", in either order: the session is reopened at launch,
/// before the app delegate is handed the handler, so its events can finish
/// first. The handler runs once.
public final class BackgroundEvents {
    private var handler: (() -> Void)?
    private var finished = false

    public init() {}

    public func handlerArrived(_ handler: @escaping () -> Void) {
        if finished {
            finished = false
            handler()
        } else {
            self.handler = handler
        }
    }

    public func eventsFinished() {
        if let handler {
            self.handler = nil
            handler()
        } else {
            finished = true
        }
    }
}
