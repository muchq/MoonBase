import XCTest
@testable import PodcastKit

final class SearchInputTests: XCTestCase {
    func testWordsAreTerms() {
        XCTAssertEqual(SearchInput("  planet money "), .terms("planet money"))
    }

    func testBlankIsNothing() {
        XCTAssertNil(SearchInput(""))
        XCTAssertNil(SearchInput("  \n"))
    }

    func testWebURLIsAFeed() {
        XCTAssertEqual(SearchInput("https://feeds.npr.org/510289/podcast.xml"),
                       .feed(URL(string: "https://feeds.npr.org/510289/podcast.xml")!))
        XCTAssertEqual(SearchInput(" http://nihongoconteppei.com/feed/podcast "),
                       .feed(URL(string: "http://nihongoconteppei.com/feed/podcast")!))
    }

    func testApplePodcastsLinkIsALookup() {
        XCTAssertEqual(SearchInput("https://podcasts.apple.com/us/podcast/planet-money/id290783428"),
                       .applePodcast(id: 290783428))
    }

    func testAppleEpisodeLinkLooksUpItsShow() {
        XCTAssertEqual(SearchInput("https://podcasts.apple.com/gb/podcast/some-episode/id290783428?i=1000712345678"),
                       .applePodcast(id: 290783428))
    }

    func testAppleLinkWithoutAnIDIsJustAURL() {
        XCTAssertEqual(SearchInput("https://podcasts.apple.com/us/charts"),
                       .feed(URL(string: "https://podcasts.apple.com/us/charts")!))
    }

    func testIDPathOffApplesSiteIsAFeed() {
        XCTAssertEqual(SearchInput("https://example.com/shows/id123"),
                       .feed(URL(string: "https://example.com/shows/id123")!))
    }

    func testNonWebURLIsSearchedAsWords() {
        XCTAssertEqual(SearchInput("ftp://x.test/feed"), .terms("ftp://x.test/feed"))
    }

    // A typed URL is a valid link long before it's finished, so only a paste
    // opens at once; a typed one opens on Return.
    func testTypingALinkOneKeyAtATimeNeverOpensIt() {
        let url = "https://feeds.npr.org/510289/podcast.xml"
        for end in url.indices {
            let old = String(url[..<end])
            let new = String(url[...end])
            XCTAssertFalse(SearchInput.opensAsEdited(from: old, to: new), new)
        }
    }

    func testPastingALinkOpensIt() {
        XCTAssertTrue(SearchInput.opensAsEdited(from: "", to: "https://feeds.npr.org/510289/podcast.xml"))
        XCTAssertTrue(SearchInput.opensAsEdited(from: "", to: "https://podcasts.apple.com/us/podcast/x/id290783428"))
    }

    func testPastingALinkOverAQueryOpensIt() {
        XCTAssertTrue(SearchInput.opensAsEdited(from: "planet money", to: "https://feeds.npr.org/510289/podcast.xml"))
        XCTAssertTrue(SearchInput.opensAsEdited(from: "https://a.test/one/long/feed.xml", to: "https://b.test/f"))
    }

    func testDeletingBackToALinkDoesNotOpenIt() {
        XCTAssertFalse(SearchInput.opensAsEdited(from: "https://a.test/feed.xmlx", to: "https://a.test/feed.xml"))
        XCTAssertFalse(SearchInput.opensAsEdited(from: "https://a.test/feed.xml extra", to: "https://a.test/feed.xml"))
    }

    func testPastingWordsDoesNotOpen() {
        XCTAssertFalse(SearchInput.opensAsEdited(from: "", to: "planet money"))
    }
}

final class DirectoryTests: XCTestCase {
    private var http: FakeHTTP!
    private var directory: PodcastDirectory!

    override func setUp() {
        http = FakeHTTP()
        directory = PodcastDirectory(client: http)
    }

    private func searchURL(_ term: String) -> URL { PodcastDirectory.searchURL(term: term, limit: 25) }

    func testSearchMapsResultsAndDropsRepeatedFeeds() async throws {
        http.serve(searchURL("planet money"), body: FixtureDirectory.planetMoney)
        let results = try await directory.search("planet money")
        XCTAssertEqual(results.map(\.title),
                       ["Planet Money", "The Indicator from Planet Money", "Planet Money Summer School"])
        let first = results[0]
        XCTAssertEqual(first.id, 290783428)
        XCTAssertEqual(first.author, "NPR")
        XCTAssertEqual(first.feedURL, URL(string: "https://feeds.npr.org/510289/podcast.xml"))
        XCTAssertEqual(first.artworkURL?.absoluteString.hasSuffix("600x600bb.jpg"), true)
        XCTAssertNotNil(first.episodeCount)
    }

    func testSearchEncodesTheTerm() async throws {
        _ = try? await directory.search("R&D + more")
        let query = try XCTUnwrap(URLComponents(url: http.requests[0].url, resolvingAgainstBaseURL: false)?.queryItems)
        XCTAssertEqual(query.first { $0.name == "term" }?.value, "R&D + more")
        XCTAssertEqual(query.first { $0.name == "media" }?.value, "podcast")
        XCTAssertFalse(http.requests[0].url.absoluteString.contains("R&D"), "the & must not start a new parameter")
    }

    /// Synthetic: Apple's directory returned no feedless show when this was
    /// written, but such a result can't be subscribed to.
    func testResultWithoutAFeedIsDropped() async throws {
        let body = #"{"resultCount":2,"results":[{"collectionId":1,"collectionName":"Exclusive"},{"collectionId":2,"collectionName":"Open","feedUrl":"https://x.test/f"}]}"#
        http.serve(searchURL("x"), body: body)
        let results = try await directory.search("x")
        XCTAssertEqual(results.map(\.id), [2])
    }

    func testResultWithANonWebFeedIsDropped() async throws {
        let body = #"{"resultCount":1,"results":[{"collectionId":1,"collectionName":"FTP","feedUrl":"ftp://x.test/f"}]}"#
        http.serve(searchURL("x"), body: body)
        let results = try await directory.search("x")
        XCTAssertEqual(results, [])
    }

    func testArtworkFallsBackToTheSmallerImage() async throws {
        let body = #"{"resultCount":1,"results":[{"collectionId":1,"collectionName":"S","feedUrl":"https://x.test/f","artworkUrl100":"https://x.test/100.jpg"}]}"#
        http.serve(searchURL("x"), body: body)
        let results = try await directory.search("x")
        XCTAssertEqual(results.first?.artworkURL?.absoluteString, "https://x.test/100.jpg")
    }

    func testHTTPErrorIsAnError() async {
        http.serve(searchURL("x"), status: 503)
        do {
            _ = try await directory.search("x")
            XCTFail("expected an error")
        } catch {
            XCTAssertEqual(error as? FeedError, .http(status: 503))
        }
    }

    func testMalformedJSONIsAnError() async {
        http.serve(searchURL("x"), body: "<html>rate limited</html>")
        do {
            _ = try await directory.search("x")
            XCTFail("expected an error")
        } catch {}
    }

    func testLookupFindsTheShow() async throws {
        http.serve(URL(string: "https://itunes.apple.com/lookup?entity=podcast&id=290783428")!, body: FixtureDirectory.lookup)
        let result = try await directory.lookup(id: 290783428)
        XCTAssertEqual(result?.title, "Planet Money")
        XCTAssertEqual(result?.feedURL, URL(string: "https://feeds.npr.org/510289/podcast.xml"))
    }

    func testLookupOfAnUnknownIDIsNil() async throws {
        http.serve(URL(string: "https://itunes.apple.com/lookup?entity=podcast&id=1")!, body: #"{"resultCount":0,"results":[]}"#)
        let result = try await directory.lookup(id: 1)
        XCTAssertNil(result)
    }
}
