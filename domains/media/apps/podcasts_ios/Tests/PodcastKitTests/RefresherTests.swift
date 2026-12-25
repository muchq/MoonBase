import XCTest
@testable import PodcastKit

/// Serves canned responses by URL and records what was asked.
final class FakeHTTP: HTTPClient, @unchecked Sendable {
    private let lock = NSLock()
    private var responses: [URL: Result<HTTPResponse, Error>] = [:]
    private(set) var requests: [HTTPRequest] = []
    private var inFlight = 0
    private(set) var maxInFlight = 0
    var delay: UInt64 = 0
    var delays: [URL: UInt64] = [:]

    func serve(_ url: URL, status: Int = 200, headers: [String: String] = [:], body: String = "") {
        lock.withLock { responses[url] = .success(HTTPResponse(status: status, headers: headers, body: Data(body.utf8))) }
    }

    func fail(_ url: URL, _ error: Error) { lock.withLock { responses[url] = .failure(error) } }

    func send(_ request: HTTPRequest) async throws -> HTTPResponse {
        let response = lock.withLock { () -> Result<HTTPResponse, Error>? in
            requests.append(request)
            inFlight += 1
            maxInFlight = max(maxInFlight, inFlight)
            return responses[request.url]
        }
        let wait = lock.withLock { delays[request.url] ?? delay }
        if wait > 0 { try? await Task.sleep(nanoseconds: wait) }
        lock.withLock { inFlight -= 1 }
        guard let response else { throw URLError(.cannotFindHost) }
        return try response.get()
    }
}

final class RefresherTests: XCTestCase {
    private let feedURL = URL(string: "https://x.test/feed.xml")!
    private let now = Date(timeIntervalSince1970: 1_800_000_000)
    private var http: FakeHTTP!
    private var library: Library!
    private var refresher: Refresher!

    override func setUpWithError() throws {
        http = FakeHTTP()
        library = try Library(database: Database(path: ":memory:"))
        let now = self.now
        refresher = Refresher(library: library, client: http, now: { now })
    }

    private func rss(_ guids: [String], title: String = "Show") -> String {
        let items = guids.map { #"<item><guid>\#($0)</guid><title>\#($0)</title><enclosure url="https://x.test/\#($0).mp3"/></item>"# }
        return "<rss><channel><title>\(title)</title>\(items.joined())</channel></rss>"
    }

    // MARK: fetch

    func testFirstFetchSendsNoValidators() async throws {
        http.serve(feedURL, body: rss(["a"]))
        _ = try await FeedFetcher(client: http).fetch(feedURL, validators: Validators())
        XCTAssertNil(http.requests[0].headers["If-None-Match"])
        XCTAssertNil(http.requests[0].headers["If-Modified-Since"])
    }

    func testFetchSendsValidatorsAndReadsThemBackCaseInsensitively() async throws {
        http.serve(feedURL, headers: ["etag": "\"v2\"", "LAST-MODIFIED": "Tue"], body: rss(["a"]))
        let result = try await FeedFetcher(client: http).fetch(feedURL, validators: Validators(etag: "\"v1\"", lastModified: "Mon"))
        XCTAssertEqual(http.requests[0].headers["If-None-Match"], "\"v1\"")
        XCTAssertEqual(http.requests[0].headers["If-Modified-Since"], "Mon")
        guard case .updated(let feed, let validators) = result else { return XCTFail("\(result)") }
        XCTAssertEqual(feed.title, "Show")
        XCTAssertEqual(validators, Validators(etag: "\"v2\"", lastModified: "Tue"))
    }

    func testNotModified() async throws {
        http.serve(feedURL, status: 304)
        let result = try await FeedFetcher(client: http).fetch(feedURL, validators: Validators(etag: "e"))
        XCTAssertEqual(result, .notModified)
    }

    func testHTTPErrorStatusIsAnError() async {
        http.serve(feedURL, status: 404, body: rss(["a"]))
        do {
            _ = try await FeedFetcher(client: http).fetch(feedURL, validators: Validators())
            XCTFail("expected an error")
        } catch {
            XCTAssertEqual(error as? FeedError, .http(status: 404))
        }
    }

    // MARK: refresh

    func testRefreshStoresEpisodesThenSkipsOn304() async throws {
        let id = try library.addPodcast(feedURL: feedURL, title: nil)
        http.serve(feedURL, headers: ["ETag": "v1"], body: rss(["a", "b"]))
        let added = try await refresher.refresh(podcastID: id)
        XCTAssertEqual(added, 2)
        XCTAssertEqual(try library.podcast(id: id)?.validators.etag, "v1")

        http.serve(feedURL, status: 304)
        let again = try await refresher.refresh(podcastID: id)
        XCTAssertEqual(again, 0)
        XCTAssertEqual(http.requests.last?.headers["If-None-Match"], "v1")
        XCTAssertEqual(try library.episodes(podcastID: id).count, 2)
        XCTAssertEqual(try library.podcast(id: id)?.lastRefreshedAt, now)
    }

    func testRefreshOfAnUnknownPodcastFetchesNothing() async throws {
        let added = try await refresher.refresh(podcastID: 404)
        XCTAssertEqual(added, 0)
        XCTAssertEqual(http.requests, [])
    }

    // MARK: subscribe

    func testSubscribeFetchesTheFeed() async throws {
        http.serve(feedURL, body: rss(["a"], title: "Real"))
        let id = try await refresher.subscribe(feedURL: feedURL)
        XCTAssertEqual(try library.podcast(id: id)?.title, "Real")
        XCTAssertEqual(try library.episodes(podcastID: id).count, 1)
    }

    func testFailedSubscribeLeavesNothingBehind() async throws {
        http.serve(feedURL, body: "<html>not a feed</html>")
        do {
            _ = try await refresher.subscribe(feedURL: feedURL)
            XCTFail("expected an error")
        } catch {}
        XCTAssertEqual(try library.podcasts(), [])
    }

    func testFailedResubscribeKeepsTheExistingPodcast() async throws {
        let id = try library.addPodcast(feedURL: feedURL, title: "Mine")
        http.serve(feedURL, status: 500)
        do {
            _ = try await refresher.subscribe(feedURL: feedURL)
            XCTFail("expected an error")
        } catch {}
        XCTAssertEqual(try library.podcast(id: id)?.title, "Mine")
    }

    // MARK: refresh all / import

    func testRefreshAllReportsFailuresWithoutStoppingTheRest() async throws {
        let good = try library.addPodcast(feedURL: feedURL, title: nil)
        let badURL = URL(string: "https://down.test/feed")!
        let bad = try library.addPodcast(feedURL: badURL, title: nil)
        http.serve(feedURL, body: rss(["a"]))
        http.fail(badURL, URLError(.timedOut))
        let report = await refresher.refreshAll()
        XCTAssertEqual(report.newEpisodes, 1)
        XCTAssertEqual(report.failed, [bad])
        XCTAssertEqual(try library.episodes(podcastID: good).count, 1)
    }

    func testRefreshAllBoundsConcurrency() async throws {
        http.delay = 5_000_000
        for i in 0..<12 {
            let url = URL(string: "https://x.test/\(i)")!
            try library.addPodcast(feedURL: url, title: nil)
            http.serve(url, body: rss(["e"]))
        }
        let report = await refresher.refreshAll(maxConcurrent: 3)
        XCTAssertEqual(report.newEpisodes, 12)
        XCTAssertLessThanOrEqual(http.maxInFlight, 3)
    }

    func testImportOPMLAddsEverySubscriptionEvenWhenSomeFeedsFail() async throws {
        let opml = """
        <opml><body>
        <outline text="Up" xmlUrl="https://x.test/feed.xml"/>
        <outline text="Down" xmlUrl="https://down.test/feed"/>
        </body></opml>
        """
        http.serve(feedURL, body: rss(["a"], title: "Up for real"))
        try library.importOPML(Data(opml.utf8))
        let report = await refresher.refreshAll()
        XCTAssertEqual(try library.podcasts().map(\.title), ["Up for real", "Down"], "in the export's order")
        XCTAssertEqual(report.failed.count, 1)
    }

    func testImportingOPMLFilesItsFolders() async throws {
        let opml = """
        <opml><body><outline text="News">
        <outline text="Up" xmlUrl="https://x.test/feed.xml"/>
        </outline></body></opml>
        """
        http.serve(feedURL, body: rss(["a"], title: "Up"))
        try library.importOPML(Data(opml.utf8))
        _ = await refresher.refreshAll()
        XCTAssertEqual(try library.folders().map(\.name), ["News"])
        XCTAssertEqual(try library.podcasts().map(\.folderID), try library.folders().map(\.id))
    }
}
