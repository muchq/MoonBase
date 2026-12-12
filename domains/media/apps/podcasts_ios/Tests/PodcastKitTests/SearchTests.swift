import XCTest
@testable import PodcastKit

@MainActor
final class SearchTests: XCTestCase {
    private var http: FakeHTTP!
    private var search: Search!

    override func setUp() async throws {
        http = FakeHTTP()
        search = Search(directory: PodcastDirectory(client: http))
    }

    private func serve(_ term: String, titles: [String]) {
        let items = titles.enumerated().map { i, t in
            #"{"collectionId":\#(i + 1),"collectionName":"\#(t)","feedUrl":"https://x.test/\#(t)"}"#
        }
        http.serve(PodcastDirectory.searchURL(term: term, limit: 25),
                   body: #"{"resultCount":\#(items.count),"results":[\#(items.joined(separator: ","))]}"#)
    }

    func testTermsSearchTheDirectory() async {
        serve("money", titles: ["Planet"])
        await search.run("money")
        XCTAssertEqual(search.state, .results([SearchResult(id: 1, title: "Planet", author: nil,
                                                            feedURL: URL(string: "https://x.test/Planet")!,
                                                            artworkURL: nil, episodeCount: nil)]))
    }

    func testAFeedURLOpensWithoutSearching() async {
        await search.run("https://x.test/feed.xml")
        XCTAssertEqual(search.state, .openFeed(URL(string: "https://x.test/feed.xml")!))
        XCTAssertEqual(http.requests, [])
    }

    func testAnAppleLinkLooksUpTheShow() async {
        http.serve(URL(string: "https://itunes.apple.com/lookup?entity=podcast&id=290783428")!, body: FixtureDirectory.lookup)
        await search.run("https://podcasts.apple.com/us/podcast/planet-money/id290783428")
        XCTAssertEqual(search.state, .openFeed(URL(string: "https://feeds.npr.org/510289/podcast.xml")!))
    }

    func testAnUnknownAppleLinkSaysSo() async {
        http.serve(URL(string: "https://itunes.apple.com/lookup?entity=podcast&id=7")!, body: #"{"resultCount":0,"results":[]}"#)
        await search.run("https://podcasts.apple.com/us/podcast/gone/id7")
        guard case .failed = search.state else { return XCTFail("\(search.state)") }
    }

    func testNoResultsIsAnEmptyList() async {
        serve("zzz", titles: [])
        await search.run("zzz")
        XCTAssertEqual(search.state, .results([]))
    }

    func testFailureIsReported() async {
        http.serve(PodcastDirectory.searchURL(term: "x", limit: 25), status: 503)
        await search.run("x")
        guard case .failed = search.state else { return XCTFail("\(search.state)") }
    }

    func testClearingTheBoxGoesIdle() async {
        serve("money", titles: ["Planet"])
        await search.run("money")
        await search.run("  ")
        XCTAssertEqual(search.state, .idle)
    }

    func testASlowEarlierSearchDoesNotOverwriteALaterOne() async {
        serve("plan", titles: ["Old"])
        serve("planet", titles: ["New"])
        http.delays[PodcastDirectory.searchURL(term: "plan", limit: 25)] = 50_000_000
        async let slow: Void = search.run("plan")
        try? await Task.sleep(nanoseconds: 5_000_000)
        await search.run("planet")
        await slow
        XCTAssertEqual(search.state.results?.map(\.title), ["New"])
    }

    /// Typing cancels the search before it; that is not a failure to show.
    func testACancelledSearchIsNotReportedAsFailing() async {
        for error in [CancellationError() as Error, URLError(.cancelled)] {
            http.fail(PodcastDirectory.searchURL(term: "x", limit: 25), error)
            await search.run("x")
            XCTAssertEqual(search.state, .searching, "\(error)")
        }
    }

    func testACancelledLookupIsNotReportedAsFailing() async {
        http.fail(URL(string: "https://itunes.apple.com/lookup?entity=podcast&id=290783428")!, URLError(.cancelled))
        await search.run("https://podcasts.apple.com/us/podcast/x/id290783428")
        XCTAssertEqual(search.state, .searching)
    }
}
