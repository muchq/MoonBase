import XCTest
@testable import PodcastKit

final class LibraryTests: XCTestCase {
    private var library: Library!
    private let t0 = Date(timeIntervalSince1970: 1_800_000_000)

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
    }

    private func feed(_ episodes: [ParsedEpisode], title: String = "Show") -> ParsedFeed {
        ParsedFeed(title: title, author: "A", summary: nil, artworkURL: URL(string: "https://x.test/a.jpg"),
                   link: nil, episodes: episodes)
    }

    private func ep(_ guid: String, published: TimeInterval? = 0, title: String? = nil) -> ParsedEpisode {
        ParsedEpisode(guid: guid, title: title ?? "Episode \(guid)", summary: nil,
                      audioURL: URL(string: "https://x.test/\(guid).mp3")!, audioType: "audio/mpeg",
                      audioLength: 100, duration: 600,
                      publishedAt: published.map { t0.addingTimeInterval($0) }, artworkURL: nil,
                      transcripts: [TranscriptLink(url: URL(string: "https://x.test/\(guid).vtt")!, type: "text/vtt", language: nil)])
    }

    private let url = URL(string: "https://x.test/feed.xml")!

    func testAddPodcastIsIdempotentByFeedURL() throws {
        let a = try library.addPodcast(feedURL: url, title: "From OPML")
        let b = try library.addPodcast(feedURL: url, title: "Other")
        XCTAssertEqual(a, b)
        XCTAssertEqual(try library.podcasts().map(\.title), ["From OPML"])
    }

    func testAddPodcastWithoutTitleUsesHost() throws {
        let id = try library.addPodcast(feedURL: url, title: nil)
        XCTAssertEqual(try library.podcast(id: id)?.title, "x.test")
    }

    func testApplyStoresMetadataEpisodesAndValidators() throws {
        let id = try library.addPodcast(feedURL: url, title: nil)
        let added = try library.apply(feed([ep("a"), ep("b")], title: "Real Title"), to: id,
                                      validators: Validators(etag: "\"v1\"", lastModified: "Mon"), at: t0)
        XCTAssertEqual(added, 2)
        let p = try XCTUnwrap(library.podcast(id: id))
        XCTAssertEqual(p.title, "Real Title")
        XCTAssertEqual(p.author, "A")
        XCTAssertEqual(p.artworkURL?.absoluteString, "https://x.test/a.jpg")
        XCTAssertEqual(p.validators, Validators(etag: "\"v1\"", lastModified: "Mon"))
        XCTAssertEqual(p.lastRefreshedAt, t0)
        let e = try XCTUnwrap(library.episodes(podcastID: id).first { $0.guid == "a" })
        XCTAssertEqual(e.transcripts, ep("a").transcripts)
        XCTAssertEqual(e.duration, 600)
        XCTAssertEqual(e.audioURL, ep("a").audioURL)
    }

    func testReapplyCountsOnlyNewEpisodesAndKeepsListeningState() throws {
        let id = try library.addPodcast(feedURL: url, title: nil)
        try library.apply(feed([ep("a")]), to: id, validators: Validators(), at: t0)
        let a = try XCTUnwrap(library.episodes(podcastID: id).first)
        try library.savePosition(321, episodeID: a.id)

        let added = try library.apply(feed([ep("b", published: 10), ep("a", title: "Renamed")]), to: id,
                                      validators: Validators(), at: t0)
        XCTAssertEqual(added, 1)
        let again = try XCTUnwrap(library.episode(id: a.id))
        XCTAssertEqual(again.title, "Renamed")
        XCTAssertEqual(again.position, 321)
    }

    func testEpisodeMissingFromFeedIsKept() throws {
        let id = try library.addPodcast(feedURL: url, title: nil)
        try library.apply(feed([ep("old"), ep("new")]), to: id, validators: Validators(), at: t0)
        try library.apply(feed([ep("new")]), to: id, validators: Validators(), at: t0)
        XCTAssertEqual(Set(try library.episodes(podcastID: id).map(\.guid)), ["old", "new"])
    }

    func testDuplicateGuidInOneFeedIsOneEpisode() throws {
        let id = try library.addPodcast(feedURL: url, title: nil)
        let added = try library.apply(feed([ep("a", title: "first"), ep("a", title: "second")]), to: id,
                                      validators: Validators(), at: t0)
        XCTAssertEqual(added, 1)
        XCTAssertEqual(try library.episodes(podcastID: id).map(\.title), ["first"])
    }

    func testSameGuidInTwoPodcastsIsTwoEpisodes() throws {
        let p1 = try library.addPodcast(feedURL: url, title: nil)
        let p2 = try library.addPodcast(feedURL: URL(string: "https://y.test/feed")!, title: nil)
        try library.apply(feed([ep("a")]), to: p1, validators: Validators(), at: t0)
        try library.apply(feed([ep("a")]), to: p2, validators: Validators(), at: t0)
        XCTAssertEqual(try library.episodes(podcastID: p2).count, 1)
    }

    func testEpisodesAreNewestFirstWithUndatedLast() throws {
        let id = try library.addPodcast(feedURL: url, title: nil)
        try library.apply(feed([ep("mid", published: 5), ep("undated", published: nil), ep("new", published: 9), ep("old", published: 1)]),
                          to: id, validators: Validators(), at: t0)
        XCTAssertEqual(try library.episodes(podcastID: id).map(\.guid), ["new", "mid", "old", "undated"])
    }

    func testPodcastsKeepTheOrderTheyWereAddedIn() throws {
        try library.addPodcast(feedURL: URL(string: "https://a.test/1")!, title: "banana")
        try library.addPodcast(feedURL: URL(string: "https://a.test/2")!, title: "Apple")
        try library.addPodcast(feedURL: URL(string: "https://a.test/3")!, title: "cherry")
        try library.addPodcast(feedURL: URL(string: "https://a.test/1")!, title: "banana again")
        XCTAssertEqual(try library.podcasts().map(\.title), ["banana", "Apple", "cherry"],
                       "re-adding a subscription leaves it where it was")
    }

    func testMarkPlayedResetsPositionAndUnplayedClearsIt() throws {
        let id = try library.addPodcast(feedURL: url, title: nil)
        try library.apply(feed([ep("a")]), to: id, validators: Validators(), at: t0)
        let e = try XCTUnwrap(library.episodes(podcastID: id).first)
        try library.savePosition(500, episodeID: e.id)
        try library.setPlayed(at: t0, episodeID: e.id)
        var now = try XCTUnwrap(library.episode(id: e.id))
        XCTAssertEqual(now.playedAt, t0)
        XCTAssertEqual(now.position, 0)
        XCTAssertTrue(now.isPlayed)
        try library.setPlayed(at: nil, episodeID: e.id)
        now = try XCTUnwrap(library.episode(id: e.id))
        XCTAssertNil(now.playedAt)
        XCTAssertFalse(now.isPlayed)
    }

    func testMarkRefreshedTouchesOnlyTheTimestamp() throws {
        let id = try library.addPodcast(feedURL: url, title: nil)
        try library.apply(feed([ep("a")]), to: id, validators: Validators(etag: "e", lastModified: nil), at: t0)
        let later = t0.addingTimeInterval(60)
        try library.markRefreshed(podcastID: id, at: later)
        let p = try XCTUnwrap(library.podcast(id: id))
        XCTAssertEqual(p.lastRefreshedAt, later)
        XCTAssertEqual(p.validators.etag, "e")
    }

    func testRemovePodcastDeletesItsEpisodes() throws {
        let keep = try library.addPodcast(feedURL: URL(string: "https://keep.test/f")!, title: nil)
        let id = try library.addPodcast(feedURL: url, title: nil)
        try library.apply(feed([ep("a")]), to: keep, validators: Validators(), at: t0)
        try library.apply(feed([ep("a")]), to: id, validators: Validators(), at: t0)
        try library.remove(podcastID: id)
        XCTAssertNil(try library.podcast(id: id))
        XCTAssertEqual(try library.episodes(podcastID: id), [])
        XCTAssertEqual(try library.episodes(podcastID: keep).count, 1)
    }

    func testLibrarySurvivesReopen() throws {
        let path = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString).path
        defer { try? FileManager.default.removeItem(atPath: path) }
        try Library(database: Database(path: path)).addPodcast(feedURL: url, title: "Kept")
        XCTAssertEqual(try Library(database: Database(path: path)).podcasts().map(\.title), ["Kept"])
    }
}
