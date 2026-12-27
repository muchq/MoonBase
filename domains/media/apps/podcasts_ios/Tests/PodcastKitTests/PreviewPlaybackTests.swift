@testable import PodcastKit
import XCTest

/// Playing from a feed's preview, without subscribing to it.
final class PreviewPlaybackTests: XCTestCase {
    private let url = URL(string: "https://x.test/feed.xml")!
    private var library: Library!

    override func setUpWithError() throws { library = try Library(database: Database(path: ":memory:")) }

    private func feed(_ guids: String..., title: String = "Show") -> ParsedFeed {
        ParsedFeed(title: title, author: "Host", artworkURL: URL(string: "https://x.test/cover.png"), episodes: guids.enumerated().map { i, guid in
            ParsedEpisode(guid: guid, title: "Ep \(guid)", summary: "notes", audioURL: URL(string: "https://x.test/\(guid).mp3")!,
                          audioType: nil, audioLength: nil, duration: 3600, publishedAt: Date(timeIntervalSince1970: Double(1000 - i)),
                          artworkURL: nil, transcripts: [])
        })
    }

    private func keep(_ index: Int = 0, of feed: ParsedFeed) throws -> Episode {
        try library.keep(feed.episodes[index], of: feed, at: url)
    }

    func testItPlaysWithoutJoiningTheLibrary() throws {
        try library.setAutoDownloadsNewPodcasts(true)
        let episode = try keep(1, of: feed("a", "b"))
        let engine = FakeEngine()
        let player = Player(library: library, engine: engine)
        try player.play(episode)
        XCTAssertEqual(player.current?.title, "Ep b")
        XCTAssertEqual(try library.podcasts(), [], "not subscribed")
        XCTAssertEqual(try library.subscriptions().feeds, [], "nor exported")
        XCTAssertEqual(try library.pendingDownloads(), [], "nor downloaded by the setting for new podcasts")
        let podcast = try XCTUnwrap(library.podcast(id: episode.podcastID))
        XCTAssertEqual(podcast.title, "Show", "the player still names it")
        XCTAssertEqual(podcast.artworkURL, URL(string: "https://x.test/cover.png"))
        XCTAssertFalse(podcast.isSubscribed)
        XCTAssertEqual(try library.episodes(podcastID: podcast.id).map(\.guid), ["b"], "only what was played is kept")
    }

    func testPlayingItAgainResumes() throws {
        let first = try keep(of: feed("a"))
        try library.savePosition(120, episodeID: first.id)
        let again = try keep(of: feed("a", title: "Renamed"))
        XCTAssertEqual(again.id, first.id)
        XCTAssertEqual(again.position, 120)
        XCTAssertEqual(try library.podcast(id: first.podcastID)?.title, "Renamed")
    }

    func testRefreshingLeavesItAlone() async throws {
        _ = try keep(of: feed("a"))
        let http = FakeHTTP()
        _ = await Refresher(library: library, client: http).refreshAll()
        XCTAssertEqual(http.requests, [])
    }

    func testSubscribingLaterKeepsTheProgressAndActsAsNew() async throws {
        let mine = try library.addPodcast(feedURL: URL(string: "https://x.test/mine.xml")!, title: "Mine")
        try library.setAutoDownloadsNewPodcasts(true)
        let episode = try keep(1, of: feed("a", "b", "c"))
        try library.savePosition(120, episodeID: episode.id)
        _ = try library.addPodcast(feedURL: URL(string: "https://x.test/other.xml")!, title: "Other")
        let http = FakeHTTP()
        http.serve(url, body: """
            <rss><channel><title>Show</title>
            <item><guid>a</guid><title>a</title><pubDate>Mon, 03 Jan 2022 00:00:00 GMT</pubDate><enclosure url="https://x.test/a.mp3"/></item>
            <item><guid>b</guid><title>b</title><pubDate>Sun, 02 Jan 2022 00:00:00 GMT</pubDate><enclosure url="https://x.test/b.mp3"/></item>
            </channel></rss>
            """)
        let id = try await Refresher(library: library, client: http).subscribe(feedURL: url)
        XCTAssertEqual(id, episode.podcastID)
        XCTAssertEqual(try library.podcasts().map(\.title), ["Mine", "Other", "Show"], "last, as any new podcast")
        XCTAssertEqual(try library.podcasts().first?.id, mine)
        XCTAssertEqual(try library.episode(id: episode.id)?.position, 120)
        XCTAssertEqual(try library.pendingDownloads().map(\.guid), ["a"], "only the latest downloads")
    }

    /// A failed subscribe used to remove the podcast, which would take the
    /// episode that's playing with it.
    func testAFailedSubscribeKeepsTheEpisode() async throws {
        let episode = try keep(of: feed("a"))
        let http = FakeHTTP()
        http.serve(url, status: 500)
        do {
            _ = try await Refresher(library: library, client: http).subscribe(feedURL: url)
            XCTFail("expected an error")
        } catch {}
        XCTAssertNotNil(try library.episode(id: episode.id))
        XCTAssertEqual(try library.podcasts(), [])
    }

    /// The preview of a feed that's in the library plays the library's episode.
    func testASubscribedFeedPlaysItsOwnEpisode() throws {
        let id = try library.addPodcast(feedURL: url, title: nil)
        try library.apply(feed("a"), to: id, validators: Validators(etag: "tag"), at: .now)
        let stored = try library.episodes(podcastID: id)[0]
        try library.savePosition(60, episodeID: stored.id)
        let before = try library.podcast(id: id)
        let episode = try keep(of: feed("a"))
        XCTAssertEqual(episode.id, stored.id)
        XCTAssertEqual(episode.position, 60)
        XCTAssertEqual(try library.podcast(id: id), before, "still subscribed, and refreshes as before")
    }

    func testABackupCarriesIt() throws {
        let episode = try keep(of: feed("a", "b"))
        try library.savePosition(120, episodeID: episode.id)
        let queued = try keep(1, of: feed("a", "b"))
        Player(library: library, engine: FakeEngine()).playLast(queued)

        let other = try Library(database: Database(path: ":memory:"))
        try other.importOPML(library.exportBackup(), replacingSettings: true)
        XCTAssertEqual(try other.podcasts(), [], "still not subscribed")
        let next = try XCTUnwrap(other.upNext().first?.episodeID.flatMap { try other.episode(id: $0) })
        XCTAssertEqual(next.guid, "b")
        XCTAssertEqual(try other.podcast(id: next.podcastID)?.title, "Show")
        XCTAssertEqual(try other.episodesWithHistory().map(\.position), [120])
    }

    /// Restoring onto a phone that has subscribed since doesn't reset the show.
    func testABackupOfItLeavesASubscriptionsSettings() throws {
        let episode = try keep(of: feed("a"))
        try library.savePosition(120, episodeID: episode.id)
        let other = try Library(database: Database(path: ":memory:"))
        let id = try other.addPodcast(feedURL: url, title: "Mine")
        try other.setSpeed(1.5, podcastID: id)
        try other.importOPML(library.exportBackup(), replacingSettings: true)
        XCTAssertEqual(try other.podcasts().map(\.speed), [1.5])
        XCTAssertEqual(try other.episodes(podcastID: id).map(\.position), [120])
    }
}
