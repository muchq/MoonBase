import Observation
import XCTest
@testable import PodcastKit

private let t0 = Date(timeIntervalSince1970: 1_800_000_000)

private func episode(_ guid: String, published: TimeInterval = 0, audio: String? = nil) -> ParsedEpisode {
    ParsedEpisode(guid: guid, title: guid, summary: nil,
                  audioURL: URL(string: audio ?? "https://x.test/\(guid).mp3")!, audioType: nil, audioLength: nil,
                  duration: 600, publishedAt: t0.addingTimeInterval(published), artworkURL: nil, transcripts: [])
}

final class LibraryDownloadTests: XCTestCase {
    private var library: Library!
    private var podcastID: Int64!

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
        podcastID = try library.addPodcast(feedURL: URL(string: "https://x.test/feed")!, title: nil)
    }

    private func apply(_ guids: [String]) throws {
        try library.apply(ParsedFeed(title: "S", episodes: guids.enumerated().map { episode($1, published: Double($0)) }),
                          to: podcastID, validators: Validators(), at: t0)
    }

    private func id(_ guid: String) throws -> Int64 {
        try library.episodes(podcastID: podcastID).first { $0.guid == guid }!.id
    }

    func testAutoDownloadIsOffByDefault() throws {
        try apply(["a"])
        XCTAssertEqual(try library.podcast(id: podcastID)?.autoDownload, false)
        XCTAssertEqual(try library.pendingDownloads(), [])
    }

    func testAutoDownloadQueuesOnlyEpisodesThatArriveAfterward() throws {
        try apply(["old"])
        try library.setAutoDownload(true, podcastID: podcastID)
        XCTAssertEqual(try library.podcast(id: podcastID)?.autoDownload, true)
        try apply(["old", "new"])
        XCTAssertEqual(try library.pendingDownloads().map(\.guid), ["new"])
    }

    func testARefreshDoesNotRequeueADeletedDownload() throws {
        try library.setAutoDownload(true, podcastID: podcastID)
        try apply(["a"])
        _ = try library.removeDownload(episodeID: id("a"))
        try apply(["a"])
        XCTAssertEqual(try library.pendingDownloads(), [])
    }

    func testRequestedDownloadsArePendingUntilRecorded() throws {
        try apply(["a", "b"])
        try library.requestDownload(episodeID: id("a"))
        try library.requestDownload(episodeID: id("b"))
        XCTAssertEqual(try library.pendingDownloads().map(\.guid), ["b", "a"], "newest first")
        try library.recordDownload(episodeID: id("b"), file: "2.mp3", bytes: 1000, at: t0)
        XCTAssertEqual(try library.pendingDownloads().map(\.guid), ["a"])
        try library.recordDownload(episodeID: id("a"), file: "1.mp3", bytes: 10, at: t0.addingTimeInterval(-1))
        XCTAssertEqual(try library.downloads().map(\.guid), ["b", "a"], "most recently downloaded first")
        try library.removeDownload(episodeID: id("a"))
        let b = try library.episode(id: id("b"))!
        XCTAssertEqual(b.download, DownloadRecord(file: "2.mp3", bytes: 1000, downloadedAt: t0))
        XCTAssertTrue(b.wantsDownload)
        XCTAssertEqual(try library.downloads().map(\.guid), ["b"])
    }

    func testRemoveDownloadForgetsTheRequestAndReturnsTheFile() throws {
        try apply(["a"])
        try library.requestDownload(episodeID: id("a"))
        try library.recordDownload(episodeID: id("a"), file: "1.mp3", bytes: 10, at: t0)
        XCTAssertEqual(try library.removeDownload(episodeID: id("a")), "1.mp3")
        let a = try library.episode(id: id("a"))!
        XCTAssertNil(a.download)
        XCTAssertFalse(a.wantsDownload)
        XCTAssertNil(try library.removeDownload(episodeID: id("a")))
    }

    func testRemovingAPodcastReturnsItsDownloadedFiles() throws {
        try apply(["a", "b"])
        try library.recordDownload(episodeID: id("a"), file: "1.mp3", bytes: 10, at: t0)
        XCTAssertEqual(try library.remove(podcastID: podcastID), ["1.mp3"])
        XCTAssertEqual(try library.downloads(), [])
    }

    func testAStorageCapSavedBeforeBackupsStillReads() throws {
        let database = try Database(path: ":memory:")
        let library = try Library(database: database)
        try database.run("INSERT INTO setting(key, value) VALUES ('storage_cap', 5000000000)")
        XCTAssertEqual(try library.storageCap(), 5_000_000_000)
    }

    func testStorageCapDefaultsToNoneAndPersists() throws {
        XCTAssertNil(try library.storageCap())
        try library.setStorageCap(5_000_000_000)
        XCTAssertEqual(try library.storageCap(), 5_000_000_000)
        try library.setStorageCap(nil)
        XCTAssertNil(try library.storageCap())
    }

    func testNewPodcastsAutoDownloadOnlyOnceAskedTo() throws {
        XCTAssertFalse(try library.autoDownloadsNewPodcasts())
        try library.setAutoDownloadsNewPodcasts(true)
        XCTAssertTrue(try library.autoDownloadsNewPodcasts())
        let added = try library.addPodcast(feedURL: URL(string: "https://x.test/new")!, title: nil)
        XCTAssertEqual(try library.podcast(id: added)?.autoDownload, true)
        XCTAssertEqual(try library.podcast(id: podcastID)?.autoDownload, false, "existing podcasts keep their choice")
        try library.addPodcast(feedURL: URL(string: "https://x.test/feed")!, title: nil)
        XCTAssertEqual(try library.podcast(id: podcastID)?.autoDownload, false, "re-adding is not adding")
        try library.setAutoDownloadsNewPodcasts(false)
        let later = try library.addPodcast(feedURL: URL(string: "https://x.test/later")!, title: nil)
        XCTAssertEqual(try library.podcast(id: later)?.autoDownload, false)
    }

    /// A new podcast's back catalog is new on its first fetch; only its
    /// latest episode is queued then, and everything that arrives after.
    func testAFirstFetchQueuesOnlyTheLatestEpisode() throws {
        try library.setAutoDownloadsNewPodcasts(true)
        podcastID = try library.addPodcast(feedURL: URL(string: "https://x.test/new")!, title: nil)
        try apply(["old", "older", "latest"])
        XCTAssertEqual(try library.pendingDownloads().map(\.guid), ["latest"])
        try apply(["old", "older", "latest", "next", "after"])
        XCTAssertEqual(Set(try library.pendingDownloads().map(\.guid)), ["latest", "next", "after"])
    }

    /// A feed that first arrives with nothing usable still has its whole
    /// catalog to come.
    func testTheFirstFetchWithEpisodesQueuesOnlyTheLatest() throws {
        try library.setAutoDownloadsNewPodcasts(true)
        podcastID = try library.addPodcast(feedURL: URL(string: "https://x.test/new")!, title: nil)
        try apply([])
        try library.markRefreshed(podcastID: podcastID, at: t0)
        try apply(["old", "older", "latest"])
        XCTAssertEqual(try library.pendingDownloads().map(\.guid), ["latest"])
    }

    func testDeletingPlayedDownloadsIsOffByDefaultAndPersists() throws {
        XCTAssertFalse(try library.deletesPlayedDownloads())
        try library.setDeletesPlayedDownloads(true)
        XCTAssertTrue(try library.deletesPlayedDownloads())
        try library.setDeletesPlayedDownloads(false)
        XCTAssertFalse(try library.deletesPlayedDownloads())
    }

    /// Nil follows Settings; set, it overrides Settings for that show alone.
    func testAShowsOverridesStartUnsetAndPersist() throws {
        let other = try library.addPodcast(feedURL: URL(string: "https://x.test/other")!, title: nil)
        XCTAssertNil(try library.podcast(id: podcastID)?.deletesPlayed)
        XCTAssertNil(try library.podcast(id: podcastID)?.speed)
        try library.setDeletesPlayed(false, podcastID: podcastID)
        try library.setSpeed(1.5, podcastID: podcastID)
        XCTAssertEqual(try library.podcast(id: podcastID)?.deletesPlayed, false)
        XCTAssertEqual(try library.podcast(id: podcastID)?.speed, 1.5)
        XCTAssertNil(try library.podcast(id: other)?.deletesPlayed)
        XCTAssertNil(try library.podcast(id: other)?.speed)
        try library.setDeletesPlayed(nil, podcastID: podcastID)
        try library.setSpeed(nil, podcastID: podcastID)
        XCTAssertNil(try library.podcast(id: podcastID)?.deletesPlayed)
        XCTAssertNil(try library.podcast(id: podcastID)?.speed)
    }

    func testUpgradingAVersionOneLibraryKeepsItsEpisodes() throws {
        let path = NSTemporaryDirectory() + "upgrade-\(UUID().uuidString).sqlite"
        defer { try? FileManager.default.removeItem(atPath: path) }
        let old = try Database(path: path)
        try old.migrate(Array(Library.migrations.prefix(1)))
        try old.run("INSERT INTO podcast(id, feed_url, title) VALUES (1, 'https://x.test/f', 'S')")
        try old.run("INSERT INTO episode(podcast_id, guid, title, audio_url) VALUES (1, 'g', 'T', 'https://x.test/g.mp3')")
        let upgraded = try Library(database: Database(path: path))
        let e = try upgraded.episodes(podcastID: 1)
        XCTAssertEqual(e.map(\.guid), ["g"])
        XCTAssertNil(e[0].download)
        XCTAssertFalse(e[0].wantsDownload)
        XCTAssertEqual(try upgraded.podcast(id: 1)?.autoDownload, false)
    }
}

final class StoragePolicyTests: XCTestCase {
    private func download(_ id: Int64, bytes: Int64, at: TimeInterval, played: Bool = false) -> Episode {
        Episode(id: id, podcastID: 1, guid: "\(id)", title: "", summary: nil, audioURL: URL(string: "https://x.test")!,
                duration: nil, publishedAt: nil, artworkURL: nil, transcripts: [], position: 0,
                playedAt: played ? t0 : nil, wantsDownload: true,
                download: DownloadRecord(file: "\(id).mp3", bytes: bytes, downloadedAt: t0.addingTimeInterval(at)))
    }

    func testNothingIsEvictedUnderTheCap() {
        let all = [download(1, bytes: 50, at: 0), download(2, bytes: 50, at: 1)]
        XCTAssertEqual(StoragePolicy.evictions(all, cap: 100, keeping: []), [])
    }

    func testPlayedGoFirstThenTheOldest() {
        let all = [
            download(1, bytes: 50, at: 0),
            download(2, bytes: 50, at: 1, played: true),
            download(3, bytes: 50, at: 2),
            download(4, bytes: 50, at: 3, played: true),
        ]
        XCTAssertEqual(StoragePolicy.evictions(all, cap: 100, keeping: []), [2, 4])
        XCTAssertEqual(StoragePolicy.evictions(all, cap: 50, keeping: []), [2, 4, 1])
    }

    func testKeptEpisodesAreNeverEvictedEvenOverTheCap() {
        let all = [download(1, bytes: 300, at: 0), download(2, bytes: 50, at: 1)]
        XCTAssertEqual(StoragePolicy.evictions(all, cap: 100, keeping: [1]), [2])
    }
}

@MainActor
final class FakeTransport: DownloadTransport {
    var started: [Int64: URL] = [:]
    var cancelled: [Int64] = []
    var running: Set<Int64> = []
    /// Runs while `activeIDs` is awaited, as a delegate callback can.
    var duringQuery: (() -> Void)?

    func start(_ episodeID: Int64, from url: URL) {
        started[episodeID] = url
        running.insert(episodeID)
    }
    func cancel(_ episodeID: Int64) {
        cancelled.append(episodeID)
        running.remove(episodeID)
    }
    /// Answers as of the end of the query.
    func activeIDs() async -> Set<Int64> {
        duringQuery?()
        return running
    }
}

@MainActor
final class DownloadsTests: XCTestCase {
    private var library: Library!
    private var transport: FakeTransport!
    private var directory: URL!
    private var downloads: Downloads!
    private var podcastID: Int64!
    private var clock = t0

    override func setUp() async throws {
        library = try Library(database: Database(path: ":memory:"))
        transport = FakeTransport()
        directory = FileManager.default.temporaryDirectory.appendingPathComponent("downloads-\(UUID().uuidString)")
        downloads = try Downloads(library: library, transport: transport, directory: directory, now: { [unowned self] in self.clock })
        podcastID = try library.addPodcast(feedURL: URL(string: "https://x.test/feed")!, title: nil)
        try library.apply(ParsedFeed(title: "S", episodes: [
            episode("a", published: 0),
            episode("b", published: 1, audio: "https://cdn.test/b.m4a?token=1"),
            episode("c", published: 2, audio: "https://cdn.test/stream"),
        ]), to: podcastID, validators: Validators(), at: t0)
    }

    override func tearDown() async throws {
        try? FileManager.default.removeItem(at: directory)
    }

    private func ep(_ guid: String) throws -> Episode {
        try library.episodes(podcastID: podcastID).first { $0.guid == guid }!
    }

    /// A finished transfer as the transport hands it over: a file outside the
    /// downloads directory.
    private func staged(_ bytes: Int = 100) throws -> URL {
        let file = FileManager.default.temporaryDirectory.appendingPathComponent("staged-\(UUID().uuidString)")
        try Data(count: bytes).write(to: file)
        return file
    }

    private func finish(_ guid: String, bytes: Int = 100) throws {
        try downloads.download(ep(guid))
        try downloads.didFinish(ep(guid).id, file: staged(bytes))
    }

    func testDownloadRequestsAndStarts() async throws {
        let a = try ep("a")
        try downloads.download(a)
        XCTAssertEqual(transport.started[a.id], a.audioURL)
        XCTAssertEqual(downloads.progress[a.id], 0)
        XCTAssertTrue(try ep("a").wantsDownload)
    }

    /// Observers hear of progress only as the whole percent a badge shows
    /// changes: each chunk would redraw every episode row, and rebuild a
    /// long-press menu open on one.
    func testProgressChangesOnlyWithTheWholePercent() throws {
        let a = try ep("a")
        try downloads.download(a)
        downloads.didProgress(a.id, fraction: 0.371)
        XCTAssertFalse(changes { downloads.didProgress(a.id, fraction: 0.374) }, "same percent")
        XCTAssertTrue(changes { downloads.didProgress(a.id, fraction: 0.38) }, "next percent")
        XCTAssertEqual(downloads.progress[a.id], 38)
    }

    /// Progress is the percent the badge shows, exactly: a fraction like 0.29
    /// is 28.999… times 100, and truncating it would skip 29%.
    func testProgressIsEveryWholePercent() throws {
        let a = try ep("a")
        try downloads.download(a)
        let shown = (1...100).map { k -> Int in
            downloads.didProgress(a.id, fraction: Double(k) / 100)
            return Int(downloads.progress[a.id] ?? -1)
        }
        XCTAssertEqual(shown, Array(1...100))
    }

    private final class Flag: @unchecked Sendable { var raised = false }

    private func changes(_ act: () -> Void) -> Bool {
        let flag = Flag()
        withObservationTracking { _ = downloads.progress } onChange: { flag.raised = true }
        act()
        return flag.raised
    }

    private func unkept() throws -> [String] { try downloads.unplayedNotKept(podcastID: podcastID).map(\.guid) }

    func testDownloadingUnplayedFetchesTheRestOfThatShow() throws {
        let other = try library.addPodcast(feedURL: URL(string: "https://x.test/other")!, title: nil)
        try library.apply(ParsedFeed(title: "O", episodes: [episode("o")]), to: other, validators: Validators(), at: t0)
        try library.setPlayed(at: t0, episodeID: ep("a").id)
        try library.savePosition(60, episodeID: ep("b").id)
        XCTAssertEqual(try unkept(), ["c", "b"], "started isn't played")
        try downloads.downloadUnplayed(podcastID: podcastID)
        XCTAssertEqual(Set(transport.started.keys), [try ep("b").id, try ep("c").id])
        XCTAssertEqual(try downloads.waiting().map(\.guid), ["c", "b"])
        XCTAssertEqual(try unkept(), [])
    }

    func testDownloadingUnplayedLeavesWhatIsKeptOrOnItsWay() throws {
        try finish("a")
        try downloads.download(ep("b"))
        transport.started = [:]
        XCTAssertEqual(try unkept(), ["c"])
        try downloads.downloadUnplayed(podcastID: podcastID)
        XCTAssertEqual(Array(transport.started.keys), [try ep("c").id])
        XCTAssertNotNil(try ep("a").download)
    }

    func testDownloadingUnplayedRetriesAFailure() throws {
        try downloads.download(ep("a"))
        downloads.didFail(try ep("a").id, message: "offline")
        transport.started = [:]
        XCTAssertEqual(try unkept(), ["c", "b", "a"])
        try downloads.downloadUnplayed(podcastID: podcastID)
        XCTAssertNotNil(transport.started[try ep("a").id])
        XCTAssertNil(downloads.failures[try ep("a").id])
    }

    func testDownloadingUnplayedKeepsTheStreamedEpisodesCache() throws {
        try downloads.cache(ep("a"))
        try downloads.didFinish(ep("a").id, file: staged())
        transport.started = [:]
        XCTAssertEqual(try unkept(), ["c", "b", "a"])
        try downloads.downloadUnplayed(podcastID: podcastID)
        XCTAssertNil(transport.started[try ep("a").id], "it's here already")
        XCTAssertEqual(try downloads.kept().map(\.guid), ["a"])
    }

    private func land(_ guid: String, bytes: Int = 100) throws {
        clock += 1
        try downloads.didFinish(ep(guid).id, file: staged(bytes))
    }

    /// Transfers run together and land in any order. What doesn't fit ends
    /// the batch; nothing unplayed goes to make room for it.
    func testDownloadingUnplayedStopsAtTheLimit() throws {
        let other = try library.addPodcast(feedURL: URL(string: "https://x.test/other")!, title: nil)
        try library.apply(ParsedFeed(title: "O", episodes: [episode("o"), episode("p")]), to: other, validators: Validators(), at: t0)
        let (o, p) = (try library.episodes(podcastID: other)[0], try library.episodes(podcastID: other)[1])
        try downloads.download(o)
        try downloads.didFinish(o.id, file: staged(100))
        try downloads.setStorageCap(250)
        try downloads.downloadUnplayed(podcastID: podcastID)
        try downloads.download(p)
        try land("b")
        try land("c")
        XCTAssertEqual(Set(try downloads.kept().map(\.guid)), ["o", "b"])
        XCTAssertEqual(try downloads.waiting().map(\.guid), ["p"], "asked for by itself, so still coming")
        XCTAssertTrue(transport.cancelled.contains(try ep("a").id))
        XCTAssertEqual(try unkept(), ["c", "a"], "still there to ask for")
        XCTAssertEqual(try FileManager.default.contentsOfDirectory(atPath: directory.path).count, 2)
    }

    func testAnOlderEpisodeThatDoesNotFitLeavesTheNewerOnes() throws {
        try downloads.setStorageCap(100)
        try downloads.downloadUnplayed(podcastID: podcastID)
        try land("b", bytes: 150)
        XCTAssertEqual(try downloads.waiting().map(\.guid), ["c"], "older ones stop with it")
        try land("c")
        XCTAssertEqual(try downloads.kept().map(\.guid), ["c"])
    }

    /// The playing episode is protected, but not at another's expense.
    func testDownloadingUnplayedNeverRemovesUnplayedForTheOnePlaying() throws {
        try finish("a")
        let c = try ep("c").id
        downloads.protected = { [c] }
        try downloads.setStorageCap(150)
        try downloads.downloadUnplayed(podcastID: podcastID)
        try land("c")
        XCTAssertEqual(try downloads.kept().map(\.guid), ["a"])
    }

    private func stream(_ guid: String) throws {
        let id = try ep(guid).id
        downloads.playing = { id }
        try downloads.cache(ep(guid))
    }

    func testAStreamedEpisodeLandsAsACacheAfterARelaunch() async throws {
        try stream("c")
        try downloads.setStorageCap(50)
        try downloads.downloadUnplayed(podcastID: podcastID)
        let playing = downloads.playing
        downloads = try Downloads(library: library, transport: transport, directory: directory, now: { [unowned self] in self.clock })
        downloads.playing = playing
        try await downloads.sync()
        try land("c")
        XCTAssertTrue(try ep("c").downloadIsCache)
        XCTAssertNotNil(try ep("c").download)
    }

    /// The limit stops the batch, not the file the stream moves onto.
    func testAStreamedEpisodeStillLandsAsACacheWhenItDoesNotFit() throws {
        try finish("a")
        try stream("c")
        try downloads.setStorageCap(150)
        try downloads.downloadUnplayed(podcastID: podcastID)
        try land("c")
        XCTAssertEqual(try downloads.kept().map(\.guid), ["a"])
        XCTAssertTrue(try ep("c").downloadIsCache)
        XCTAssertNotNil(downloads.playableURL(for: try ep("c")))
        XCTAssertFalse(try ep("b").wantsDownload, "the batch still stops")
    }

    func testStoppingTheBatchLeavesTheStreamedEpisodeComing() throws {
        try stream("a")
        try downloads.setStorageCap(50)
        try downloads.downloadUnplayed(podcastID: podcastID)
        try land("c")
        XCTAssertFalse(transport.cancelled.contains(try ep("a").id))
        try land("a")
        XCTAssertTrue(try ep("a").downloadIsCache)
        XCTAssertNotNil(try ep("a").download)
        XCTAssertEqual(try downloads.kept(), [])
    }

    func testDownloadingUnplayedKeepsACacheThatFits() throws {
        try finish("a")
        try downloads.cache(ep("c"))
        try land("c")
        try downloads.setStorageCap(200)
        try downloads.downloadUnplayed(podcastID: podcastID)
        XCTAssertEqual(Set(try downloads.kept().map(\.guid)), ["a", "c"])
    }

    func testDownloadingUnplayedLeavesACacheThatDoesNotFit() throws {
        try finish("a")
        try downloads.cache(ep("c"))
        try land("c")
        try downloads.setStorageCap(150)
        try downloads.downloadUnplayed(podcastID: podcastID)
        XCTAssertEqual(try downloads.kept().map(\.guid), ["a"])
        XCTAssertTrue(try ep("c").downloadIsCache, "still there for the episode playing")
        XCTAssertNotNil(try ep("c").download)
    }

    func testDownloadingUnplayedReplacesPlayedDownloads() throws {
        try finish("a")
        try library.setPlayed(at: t0, episodeID: ep("a").id)
        try downloads.setStorageCap(200)
        try downloads.downloadUnplayed(podcastID: podcastID)
        try land("c")
        try land("b")
        XCTAssertEqual(try downloads.kept().map(\.guid), ["b", "c"])
    }

    func testTheLimitHoldsForABatchFinishedAfterARelaunch() async throws {
        try downloads.setStorageCap(100)
        try downloads.downloadUnplayed(podcastID: podcastID)
        downloads = try Downloads(library: library, transport: transport, directory: directory, now: { [unowned self] in self.clock })
        try await downloads.sync()
        for guid in ["b", "c", "a"] { try land(guid) }
        XCTAssertEqual(try downloads.kept().map(\.guid), ["b"])
        XCTAssertEqual(try downloads.waiting(), [])
    }

    func testFinishedFileMovesIntoTheDirectoryKeepingTheExtension() async throws {
        try finish("a", bytes: 123)
        try finish("b")
        try finish("c")
        let a = try ep("a")
        XCTAssertEqual(a.download?.file, "\(a.id).mp3")
        XCTAssertEqual(a.download?.bytes, 123)
        XCTAssertEqual(a.download?.downloadedAt, t0)
        XCTAssertEqual(try ep("b").download?.file, "\(try ep("b").id).m4a", "the query string is not the extension")
        XCTAssertEqual(try ep("c").download?.file, "\(try ep("c").id).mp3",
                       "AVPlayer needs an extension to play a local file")
        XCTAssertTrue(FileManager.default.fileExists(atPath: directory.appendingPathComponent(a.download!.file).path))
        XCTAssertNil(downloads.progress[a.id])
    }

    func testPlayableURLIsTheFileOnceDownloadedElseTheStream() async throws {
        let a = try ep("a")
        XCTAssertEqual(downloads.playableURL(for: a), a.audioURL)
        try finish("a")
        let local = downloads.playableURL(for: try ep("a"))
        XCTAssertTrue(local.isFileURL)
        XCTAssertEqual(local.lastPathComponent, "\(a.id).mp3")
    }

    /// `downloads.finished` wired as AppModel wires it. Streaming glitches end
    /// once the file lands.
    func testThePlayingEpisodeSwitchesToItsDownloadWhereItIs() async throws {
        let engine = FakeEngine()
        let player = Player(library: library, engine: engine)
        player.source = { [downloads] in downloads!.playableURL(for: $0) }
        downloads.finished = { _ in player.reloadSource() }
        try player.play(ep("a"))
        engine.currentTime = 321
        try finish("a")
        XCTAssertEqual(engine.loaded?.0, directory.appendingPathComponent("\(try ep("a").id).mp3"))
        XCTAssertEqual(engine.loaded?.1, 321)
        XCTAssertEqual(engine.playingRate, 1.0)
    }

    /// Every landing reloads; one the player can't look up leaves it be.
    func testAnotherLandingKeepsThePlayingEpisodeOnItsFile() async throws {
        let engine = FakeEngine()
        let player = Player(library: library, engine: engine)
        player.source = { [downloads] in downloads!.playableURL(for: $0) }
        downloads.finished = { _ in player.reloadSource() }
        try finish("a")
        try player.play(ep("a"))
        let file = try XCTUnwrap(engine.loaded?.0)
        XCTAssertTrue(file.isFileURL)
        let other = try library.addPodcast(feedURL: URL(string: "https://y.test/feed")!, title: nil)
        try library.apply(ParsedFeed(title: "T", episodes: [episode("z")]), to: other,
                          validators: Validators(), at: t0)
        _ = try library.remove(podcastID: podcastID)
        engine.loaded = nil
        let z = try XCTUnwrap(library.episodes(podcastID: other).first)
        try downloads.download(z)
        try downloads.didFinish(z.id, file: staged(100))
        XCTAssertNil(engine.loaded, "still on \(file.lastPathComponent)")
    }

    /// The player and downloads, wired as AppModel wires them.
    private func wiredPlayer() -> (Player, FakeEngine) {
        let engine = FakeEngine()
        let player = Player(library: library, engine: engine)
        player.source = { [downloads] in downloads!.playableURL(for: $0) }
        player.played = { [downloads] in try? downloads!.cache($0) }
        downloads.finished = { _ in player.reloadSource() }
        downloads.protected = { Set([player.current?.id].compactMap { $0 }) }
        return (player, engine)
    }

    /// Once the file lands the player moves onto it, off a flaky stream.
    func testStreamingAnEpisodeDownloadsIt() async throws {
        let (player, _) = wiredPlayer()
        let a = try ep("a")
        try player.play(a)
        XCTAssertEqual(transport.started[a.id], a.audioURL)
    }

    func testPlayingItAgainDoesNotRestartItsDownload() async throws {
        let (player, _) = wiredPlayer()
        try player.play(ep("a"))
        try downloads.didFinish(ep("a").id, file: staged())
        try player.setPlayed(true, episodeID: ep("a").id)
        transport.started = [:]
        try player.play(ep("a"))
        XCTAssertEqual(transport.started, [:])
        XCTAssertNotNil(try ep("a").download)
    }

    func testADownloadedEpisodeIsNotFetchedAgain() async throws {
        let (player, engine) = wiredPlayer()
        try finish("a")
        transport.started = [:]
        try player.play(ep("a"))
        XCTAssertTrue(try XCTUnwrap(engine.loaded?.0).isFileURL)
        XCTAssertEqual(transport.started, [:])
    }

    /// Streaming downloads a cache of the playing episode only, not one of
    /// the user's downloads.
    func testSwitchingEpisodesDropsThePreviousCache() async throws {
        let (player, _) = wiredPlayer()
        try player.play(ep("a"))
        try downloads.didFinish(ep("a").id, file: staged())
        try player.play(ep("b"))
        try player.play(ep("c"))
        XCTAssertNil(try ep("a").download)
        XCTAssertFalse(try ep("a").wantsDownload)
        XCTAssertFalse(FileManager.default.fileExists(atPath: directory.appendingPathComponent("\(try ep("a").id).mp3").path))
        XCTAssertTrue(transport.cancelled.contains(try ep("b").id), "still in flight")
        XCTAssertFalse(try ep("b").wantsDownload)
        XCTAssertTrue(try ep("c").wantsDownload)
    }

    func testAPlayedCacheGoesOnceNothingPlaysIt() async throws {
        let (player, _) = wiredPlayer()
        try player.play(ep("a"))
        try downloads.didFinish(ep("a").id, file: staged())
        try library.setPlayed(at: t0, episodeID: ep("a").id)
        try downloads.cleanUp()
        XCTAssertNotNil(try ep("a").download, "still playing")
        downloads.protected = { [] }
        try downloads.cleanUp()
        XCTAssertNil(try ep("a").download, "even with delete-after-played off")
    }

    func testACacheNeverEvictsTheUsersDownloads() async throws {
        let (player, _) = wiredPlayer()
        try library.setStorageCap(100)
        try finish("a")
        try player.play(ep("b"))
        try downloads.didFinish(ep("b").id, file: staged())
        XCTAssertNotNil(try ep("a").download)
        downloads.protected = { [] }
        try finish("c")
        XCTAssertNotNil(try ep("b").download, "nor is one evicted")
    }

    func testCachesAreNotListedAsDownloads() async throws {
        let (player, _) = wiredPlayer()
        try finish("a")
        try player.play(ep("b"))
        try downloads.didFinish(ep("b").id, file: staged())
        XCTAssertEqual(try downloads.kept().map(\.guid), ["a"])
        XCTAssertEqual(try downloads.totalBytes(), 100)
        XCTAssertFalse(downloads.isKept(try ep("b")))
        XCTAssertTrue(downloads.isKept(try ep("a")))
        try player.play(ep("c"))
        try downloads.delete(ep("a").id)
        try downloads.download(ep("a"))
        XCTAssertEqual(try downloads.waiting().map(\.guid), ["a"])
        XCTAssertFalse(downloads.isKept(try ep("c")), "in flight")
    }

    func testDownloadingTheCachedEpisodeKeepsItWithoutRefetching() async throws {
        let (player, _) = wiredPlayer()
        try player.play(ep("a"))
        try downloads.didFinish(ep("a").id, file: staged())
        transport.started = [:]
        try downloads.download(ep("a"))
        XCTAssertEqual(transport.started, [:], "already landed")
        try player.play(ep("b"))
        transport.started = [:]
        try downloads.download(ep("b"))
        XCTAssertEqual(transport.started, [:], "already in flight")
        try player.play(ep("c"))
        XCTAssertNotNil(try ep("a").download)
        XCTAssertTrue(try ep("b").wantsDownload)
        try downloads.delete(ep("c").id)
        transport.started = [:]
        try downloads.download(ep("c"))
        XCTAssertNotNil(transport.started[try ep("c").id], "no longer a cache")
        XCTAssertTrue(downloads.isKept(try ep("a")))
        XCTAssertTrue(downloads.isKept(try ep("b")))
    }

    /// Keeping a landed cache is a finished download, so whatever waits on
    /// one (auto-transcription) sees it.
    func testKeepingALandedCacheFinishesIt() async throws {
        let (player, _) = wiredPlayer()
        try player.play(ep("a"))
        try downloads.didFinish(ep("a").id, file: staged())
        var finished: [Int64] = []
        downloads.finished = { finished.append($0) }
        try downloads.download(ep("a"))
        XCTAssertEqual(finished, [try ep("a").id])
    }

    /// Downloading an episode already played is asking to keep it.
    func testKeepingAPlayedCacheSurvivesDeleteAfterPlayed() async throws {
        let (player, _) = wiredPlayer()
        try library.setDeletesPlayedDownloads(true)
        try player.play(ep("a"))
        try downloads.didFinish(ep("a").id, file: staged())
        try library.setPlayed(at: t0.addingTimeInterval(60), episodeID: ep("a").id)
        clock = t0.addingTimeInterval(120)
        try downloads.download(ep("a"))
        try player.play(ep("b"))
        try downloads.cleanUp()
        XCTAssertNotNil(try ep("a").download)
    }

    func testKeepingACacheAppliesTheCap() async throws {
        let (player, _) = wiredPlayer()
        try library.setStorageCap(100)
        try finish("a")
        try player.play(ep("b"))
        try downloads.didFinish(ep("b").id, file: staged())
        try downloads.download(ep("b"))
        XCTAssertNil(try ep("a").download, "oldest goes")
        XCTAssertEqual(try downloads.totalBytes(), 100)
    }

    func testRetryingAFailedCacheRefetches() async throws {
        let (player, _) = wiredPlayer()
        try player.play(ep("a"))
        downloads.didFail(try ep("a").id, message: "offline")
        transport.started = [:]
        try downloads.download(ep("a"))
        XCTAssertNotNil(transport.started[try ep("a").id])
    }

    func testPlayableURLStreamsWhenTheFileIsMissing() async throws {
        try finish("a")
        let a = try ep("a")
        try FileManager.default.removeItem(at: directory.appendingPathComponent(a.download!.file))
        XCTAssertEqual(downloads.playableURL(for: a), a.audioURL)
    }

    func testDeleteCancelsForgetsAndRemovesTheFile() async throws {
        try finish("a")
        let a = try ep("a")
        let file = directory.appendingPathComponent(a.download!.file)
        try downloads.delete(a.id)
        XCTAssertEqual(transport.cancelled, [a.id])
        XCTAssertNil(try ep("a").download)
        XCTAssertFalse(FileManager.default.fileExists(atPath: file.path))
    }

    func testAFinishForADeletedRequestIsDiscarded() async throws {
        let a = try ep("a")
        try downloads.download(a)
        try downloads.delete(a.id)
        let file = try staged()
        try downloads.didFinish(a.id, file: file)
        XCTAssertNil(try ep("a").download)
        XCTAssertFalse(FileManager.default.fileExists(atPath: file.path))
        XCTAssertEqual(try FileManager.default.contentsOfDirectory(atPath: directory.path), [])
    }

    func testFailureIsReportedAndTheRequestKept() async throws {
        let a = try ep("a")
        try downloads.download(a)
        downloads.didFail(a.id, message: "HTTP 404")
        XCTAssertEqual(downloads.failures[a.id], "HTTP 404")
        XCTAssertNil(downloads.progress[a.id])
        XCTAssertEqual(try library.pendingDownloads().map(\.id), [a.id])
        try downloads.download(a)
        XCTAssertNil(downloads.failures[a.id], "a retry clears the failure")
    }

    func testProgressIsTracked() async throws {
        let a = try ep("a")
        try downloads.download(a)
        downloads.didProgress(a.id, fraction: 0.5)
        XCTAssertEqual(downloads.progress[a.id], 50)
    }

    func testFinishingOverTheCapEvictsButNeverTheProtectedOrNewest() async throws {
        try library.setStorageCap(250)
        try finish("a")
        try library.setPlayed(at: t0, episodeID: ep("a").id)
        try finish("b")
        downloads.protected = { [try! self.ep("b").id] }
        try finish("c")
        XCTAssertNil(try ep("a").download, "played goes first")
        XCTAssertNotNil(try ep("b").download)
        XCTAssertNotNil(try ep("c").download)
        try library.setStorageCap(100)
        try finish("a")
        XCTAssertNotNil(try ep("a").download, "the download that just finished stays")
        XCTAssertNotNil(try ep("b").download, "protected")
        XCTAssertNil(try ep("c").download)
    }

    func testLoweringTheCapEvictsNowButNotTheProtected() async throws {
        for (i, guid) in ["a", "b", "c"].enumerated() {
            clock = t0.addingTimeInterval(Double(i))
            try finish(guid)
        }
        downloads.protected = { [try! self.ep("a").id] }
        let before = downloads.changes
        try downloads.setStorageCap(200)
        XCTAssertEqual(try library.storageCap(), 200)
        XCTAssertNotNil(try ep("a").download)
        XCTAssertNil(try ep("b").download, "oldest unprotected first")
        XCTAssertNotNil(try ep("c").download)
        XCTAssertGreaterThan(downloads.changes, before, "views see the deletion")
        try downloads.setStorageCap(nil)
        XCTAssertNil(try library.storageCap())
    }

    func testAnyCapChangeCountsAsAChange() async throws {
        let before = downloads.changes
        try downloads.setStorageCap(1_000_000_000)
        XCTAssertGreaterThan(downloads.changes, before, "the picker re-reads the cap through changes")
    }

    func testSyncStartsPendingAndCancelsUnwanted() async throws {
        let a = try ep("a"), b = try ep("b")
        try library.requestDownload(episodeID: a.id)
        transport.running = [b.id]
        try await downloads.sync()
        XCTAssertEqual(transport.started.keys.sorted(), [a.id])
        XCTAssertEqual(transport.cancelled, [b.id])
    }

    func testSyncDoesNotRestartADownloadThatFinishesWhileItAsks() async throws {
        let a = try ep("a")
        try downloads.download(a)
        transport.running = []
        transport.started = [:]
        let file = try staged()
        transport.duringQuery = { try! self.downloads.didFinish(a.id, file: file) }
        try await downloads.sync()
        XCTAssertEqual(transport.started, [:])
        XCTAssertNil(downloads.progress[a.id])
    }

    func testSyncDoesNotRestartADownloadDeletedWhileItAsks() async throws {
        let a = try ep("a")
        try library.requestDownload(episodeID: a.id)
        transport.duringQuery = { try! self.downloads.delete(a.id) }
        try await downloads.sync()
        XCTAssertEqual(transport.started, [:])
        XCTAssertNil(downloads.progress[a.id])
    }

    func testSyncDoesNotCancelADownloadStartedWhileItAsks() async throws {
        let a = try ep("a")
        transport.duringQuery = { try! self.downloads.download(a) }
        try await downloads.sync()
        XCTAssertEqual(transport.cancelled, [])
        XCTAssertEqual(transport.started.keys.sorted(), [a.id], "started once")
        XCTAssertNotNil(downloads.progress[a.id])
    }

    func testARetryThatSucceedsClearsTheFailure() async throws {
        let a = try ep("a")
        try downloads.download(a)
        downloads.didFail(a.id, message: "HTTP 500")
        transport.running = []
        try await downloads.sync()
        try downloads.didFinish(a.id, file: staged())
        XCTAssertNil(downloads.failures[a.id])
    }

    func testASecondFinishDoesNotReplaceTheFile() async throws {
        try finish("a", bytes: 10)
        let a = try ep("a")
        try downloads.didFinish(a.id, file: staged(20))
        XCTAssertEqual(try ep("a").download?.bytes, 10, "the file a player may hold is left alone")
    }

    func testSyncDoesNotRestartARunningDownload() async throws {
        let a = try ep("a")
        try downloads.download(a)
        transport.started = [:]
        try await downloads.sync()
        XCTAssertEqual(transport.started, [:])
        XCTAssertEqual(transport.cancelled, [])
    }

    func testSyncForgetsMissingFilesAndDeletesOrphans() async throws {
        try finish("a")
        try finish("b")
        let a = try ep("a")
        try FileManager.default.removeItem(at: directory.appendingPathComponent(a.download!.file))
        let orphan = directory.appendingPathComponent("999.mp3")
        try Data().write(to: orphan)
        try await downloads.sync()
        XCTAssertNil(try ep("a").download)
        XCTAssertFalse(try ep("a").wantsDownload, "not fetched again behind the user's back")
        XCTAssertNotNil(try ep("b").download)
        XCTAssertFalse(FileManager.default.fileExists(atPath: orphan.path))
    }

    /// A restored backup has the library but not the files: a file found
    /// missing wasn't deleted by the user, so its transcript stays.
    func testSyncKeepsTheTranscriptOfAFileFoundMissing() async throws {
        try library.setDeletesTranscriptsWithDownloads(true)
        try finish("a")
        let a = try ep("a")
        try library.saveTranscript([Cue(start: 0, end: 1, text: "heard")], episodeID: a.id, source: .onDevice)
        try FileManager.default.removeItem(at: directory.appendingPathComponent(a.download!.file))
        try await downloads.sync()
        XCTAssertNil(try ep("a").download)
        XCTAssertNotNil(try library.transcript(episodeID: a.id))
    }

    func testUnsubscribingDeletesTheFiles() async throws {
        try finish("a")
        let file = directory.appendingPathComponent(try ep("a").download!.file)
        try downloads.removePodcast(podcastID)
        XCTAssertFalse(FileManager.default.fileExists(atPath: file.path))
        XCTAssertNil(try library.podcast(id: podcastID))
    }

    func testChangesCountsEveryLibraryWrite() async throws {
        let a = try ep("a")
        var last = downloads.changes
        func bumped() -> Bool { defer { last = downloads.changes }; return downloads.changes > last }
        try downloads.download(a)
        XCTAssertTrue(bumped(), "download")
        try downloads.didFinish(a.id, file: staged())
        XCTAssertTrue(bumped(), "finish")
        try downloads.delete(a.id)
        XCTAssertTrue(bumped(), "delete")
        try await downloads.sync()
        XCTAssertTrue(bumped(), "sync")
        downloads.didProgress(a.id, fraction: 0.5)
        XCTAssertFalse(bumped(), "progress writes nothing")
    }

    func testDeletingAnInFlightOrFailedDownloadClearsItsState() async throws {
        let a = try ep("a"), b = try ep("b")
        try downloads.download(a)
        downloads.didProgress(a.id, fraction: 0.4)
        try downloads.download(b)
        downloads.didFail(b.id, message: "HTTP 500")
        try downloads.delete(a.id)
        try downloads.delete(b.id)
        XCTAssertNil(downloads.progress[a.id])
        XCTAssertNil(downloads.failures[b.id])
    }

    func testProgressAfterDeleteIsIgnored() async throws {
        let a = try ep("a")
        try downloads.download(a)
        try downloads.delete(a.id)
        downloads.didProgress(a.id, fraction: 0.6)
        XCTAssertNil(downloads.progress[a.id], "a callback queued before the cancel")
    }

    func testAfterARelaunchSyncTracksTransfersStillRunning() async throws {
        let a = try ep("a")
        try library.requestDownload(episodeID: a.id)
        transport.running = [a.id]
        let relaunched = try Downloads(library: library, transport: transport, directory: directory)
        try await relaunched.sync()
        XCTAssertEqual(relaunched.progress[a.id], 0)
        relaunched.didProgress(a.id, fraction: 0.3)
        XCTAssertEqual(relaunched.progress[a.id], 30)
        XCTAssertEqual(transport.started, [:])
    }

    func testUnsubscribingMidTransferCancelsIt() async throws {
        let a = try ep("a")
        try downloads.download(a)
        let before = downloads.changes
        try downloads.removePodcast(podcastID)
        XCTAssertEqual(transport.cancelled, [a.id])
        XCTAssertNil(downloads.progress[a.id])
        XCTAssertGreaterThan(downloads.changes, before, "views see the deletion")
    }

    func testAStrayFileWhereTheDownloadGoesIsReplaced() async throws {
        let a = try ep("a")
        try Data(count: 5).write(to: directory.appendingPathComponent("\(a.id).mp3"))
        try finish("a", bytes: 50)
        XCTAssertEqual(try ep("a").download?.bytes, 50)
    }

    func testFileExtensionRules() {
        XCTAssertEqual(Downloads.fileExtension(of: URL(string: "https://x.test/a.MP3")!), "mp3")
        XCTAssertEqual(Downloads.fileExtension(of: URL(string: "https://x.test/a.aac")!), "aac")
        XCTAssertEqual(Downloads.fileExtension(of: URL(string: "https://x.test/a.flac")!), "flac")
        XCTAssertEqual(Downloads.fileExtension(of: URL(string: "https://x.test/a.toolong")!), "mp3")
        XCTAssertEqual(Downloads.fileExtension(of: URL(string: "https://x.test/a.m-4")!), "mp3")
    }

    func testSyncEnforcesTheCapOnceThePlayingEpisodeIsReleased() async throws {
        try finish("a")
        try finish("b")
        let a = try ep("a")
        downloads.protected = { [a.id] }
        try library.setStorageCap(100)
        try await downloads.sync()
        XCTAssertNotNil(try ep("a").download, "still playing")
        downloads.protected = { [] }
        try await downloads.sync()
        XCTAssertEqual(try downloads.totalBytes(), 100, "back under the cap")
    }

    func testPlayedDownloadsStayUnlessAskedToGo() async throws {
        try finish("a")
        try library.setPlayed(at: t0, episodeID: ep("a").id)
        try downloads.cleanUp()
        XCTAssertNotNil(try ep("a").download)
    }

    func testTurningOnDeleteAfterPlayedDeletesPlayedDownloadsButNotThePlaying() async throws {
        try finish("a")
        try finish("b")
        try finish("c")
        let (a, b) = (try ep("a"), try ep("b"))
        try library.setPlayed(at: t0, episodeID: a.id)
        try library.setPlayed(at: t0, episodeID: b.id)
        downloads.protected = { [b.id] }
        try library.setDeletesPlayedDownloads(true)
        let before = downloads.changes
        try downloads.cleanUp()
        XCTAssertNil(try ep("a").download)
        XCTAssertFalse(FileManager.default.fileExists(atPath: directory.appendingPathComponent("\(a.id).mp3").path))
        XCTAssertNotNil(try ep("b").download, "still the current episode")
        XCTAssertNotNil(try ep("c").download, "unplayed")
        XCTAssertGreaterThan(downloads.changes, before, "views see the deletion")
        downloads.protected = { [] }
        try downloads.cleanUp()
        XCTAssertNil(try ep("b").download, "gone once released")
    }

    func testOnceOnAnEpisodePlayedLaterIsDeletedOnCleanUp() async throws {
        try downloads.setDeletesPlayed(true)
        try finish("a")
        try downloads.cleanUp()
        XCTAssertNotNil(try ep("a").download, "unplayed")
        try library.setPlayed(at: t0, episodeID: ep("a").id)
        try downloads.cleanUp()
        XCTAssertNil(try ep("a").download)
    }

    /// Downloading an episode you've already played is asking to keep it.
    func testAPlayedEpisodeDownloadedAgainIsKept() async throws {
        try downloads.setDeletesPlayed(true)
        try library.setPlayed(at: t0, episodeID: ep("a").id)
        clock = t0.addingTimeInterval(60)
        try finish("a")
        try downloads.cleanUp()
        XCTAssertNotNil(try ep("a").download)
        try library.setPlayed(at: clock.addingTimeInterval(60), episodeID: ep("a").id)
        try downloads.cleanUp()
        XCTAssertNil(try ep("a").download, "played again after the download")
    }

    func testSyncDeletesPlayedDownloadsWhenOn() async throws {
        try finish("a")
        try library.setPlayed(at: t0, episodeID: ep("a").id)
        try library.setDeletesPlayedDownloads(true)
        try await downloads.sync()
        XCTAssertNil(try ep("a").download)
    }

    /// A played download of `podcastID`'s and one of another show's, with
    /// Settings as `global` and the first show set to `override`: which survive.
    private func keptAfterPlaying(global: Bool, override: Bool?) throws -> (show: Bool, other: Bool) {
        let otherID = try library.addPodcast(feedURL: URL(string: "https://x.test/other")!, title: nil)
        try library.apply(ParsedFeed(title: "O", episodes: [episode("o")]), to: otherID, validators: Validators(), at: t0)
        let o = try library.episodes(podcastID: otherID)[0]
        try finish("a")
        try downloads.download(o)
        try downloads.didFinish(o.id, file: staged())
        try library.setPlayed(at: t0, episodeID: ep("a").id)
        try library.setPlayed(at: t0, episodeID: o.id)
        try library.setDeletesPlayedDownloads(global)
        try library.setDeletesPlayed(override, podcastID: podcastID)
        try downloads.cleanUp()
        return (try ep("a").download != nil, try library.episode(id: o.id)?.download != nil)
    }

    func testAShowSetToAlwaysDeletesPlayedDownloadsWhileSettingsKeepsThem() async throws {
        let kept = try keptAfterPlaying(global: false, override: true)
        XCTAssertFalse(kept.show)
        XCTAssertTrue(kept.other, "the rest follow Settings")
    }

    func testAShowSetToNeverKeepsPlayedDownloadsWhileSettingsDeletesThem() async throws {
        let kept = try keptAfterPlaying(global: true, override: false)
        XCTAssertTrue(kept.show)
        XCTAssertFalse(kept.other, "the rest follow Settings")
    }

    func testAShowOnDefaultDeletesPlayedDownloadsWhenSettingsDoes() async throws {
        XCTAssertFalse(try keptAfterPlaying(global: true, override: nil).show)
    }

    func testAShowOnDefaultKeepsPlayedDownloadsWhenSettingsDoes() async throws {
        XCTAssertTrue(try keptAfterPlaying(global: false, override: nil).show)
    }

    /// As turning it on in Settings does: what's already played goes.
    func testSettingAShowToAlwaysDeletesWhatItHasPlayed() async throws {
        try finish("a")
        try library.setPlayed(at: t0, episodeID: ep("a").id)
        let before = downloads.changes
        try downloads.setDeletesPlayed(true, podcastID: podcastID)
        XCTAssertNil(try ep("a").download)
        XCTAssertGreaterThan(downloads.changes, before, "views see the change")
        XCTAssertEqual(try library.podcast(id: podcastID)?.deletesPlayed, true)
    }

    func testUnsubscribingAfterARelaunchCancelsPendingTransfers() async throws {
        let a = try ep("a")
        try library.requestDownload(episodeID: a.id)
        let relaunched = try Downloads(library: library, transport: transport, directory: directory)
        try relaunched.removePodcast(podcastID)
        XCTAssertEqual(transport.cancelled, [a.id], "progress is empty before the first sync")
    }

    func testUnsubscribingClearsFailures() async throws {
        let a = try ep("a")
        try downloads.download(a)
        downloads.didFail(a.id, message: "HTTP 500")
        try downloads.removePodcast(podcastID)
        XCTAssertNil(downloads.failures[a.id], "a reused episode id would inherit it")
    }

    func testAPermanentFailureIsNotRetried() async throws {
        let a = try ep("a")
        try downloads.download(a)
        downloads.didFail(a.id, message: "HTTP 404", retry: false)
        XCTAssertEqual(downloads.failures[a.id], "HTTP 404")
        XCTAssertFalse(try ep("a").wantsDownload)
        transport.running = []
        transport.started = [:]
        try await downloads.sync()
        XCTAssertEqual(transport.started, [:])
        XCTAssertEqual(downloads.failures[a.id], "HTTP 404", "still shown until the user retries")
    }

    func testAFailureAfterTheFileIsRecordedIsIgnored() async throws {
        try finish("a")
        downloads.didFail(try ep("a").id, message: "eviction failed")
        XCTAssertNil(downloads.failures[try ep("a").id])
    }

    func testTotalBytes() async throws {
        try finish("a", bytes: 100)
        try finish("b", bytes: 50)
        XCTAssertEqual(try downloads.totalBytes(), 150)
    }
}

final class BackgroundEventsTests: XCTestCase {
    func testTheHandlerRunsWhenEventsFinishAfterIt() {
        let latch = BackgroundEvents()
        var calls = 0
        latch.handlerArrived { calls += 1 }
        XCTAssertEqual(calls, 0)
        latch.eventsFinished()
        XCTAssertEqual(calls, 1)
    }

    func testTheHandlerRunsWhenEventsFinishedBeforeItArrived() {
        let latch = BackgroundEvents()
        var calls = 0
        latch.eventsFinished()
        latch.handlerArrived { calls += 1 }
        XCTAssertEqual(calls, 1, "the session was reopened before the app delegate ran")
    }

    func testTheHandlerRunsOnce() {
        let latch = BackgroundEvents()
        var calls = 0
        latch.handlerArrived { calls += 1 }
        latch.eventsFinished()
        latch.eventsFinished()
        XCTAssertEqual(calls, 1)
    }
}
