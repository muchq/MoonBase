import XCTest
@testable import PodcastKit

/// Reading VTT and SRT. A link's declared type is not trusted: the file's
/// own header decides.
final class TranscriptParserTests: XCTestCase {
    private func cues(_ text: String) -> [Cue]? { TranscriptParser.cues(from: Data(text.utf8)) }

    func testWebVTT() {
        let vtt = """
        WEBVTT - an episode

        NOTE written by hand

        STYLE
        ::cue { color: red }

        intro
        00:00:01.000 --> 00:00:04.500 align:start
        <v Alice>Hello &amp; welcome</v>
        to the show.

        01:02.250 --> 01:03.000
        <c.loud>Short</c> <00:01:02.500>stamps
        """
        XCTAssertEqual(cues(vtt), [
            Cue(start: 1, end: 4.5, text: "Hello & welcome to the show.", speaker: "Alice"),
            Cue(start: 62.25, end: 63, text: "Short stamps", speaker: nil),
        ])
    }

    func testSubRip() {
        let srt = "1\r\n00:00:01,000 --> 00:00:02,000\r\n<i>First</i>\r\nline\r\n\r\n"
            + "2\r\n01:00:00,500 --> 01:00:01,000\r\nSecond\r\n"
        XCTAssertEqual(cues(srt), [
            Cue(start: 1, end: 2, text: "First line", speaker: nil),
            Cue(start: 3600.5, end: 3601, text: "Second", speaker: nil),
        ])
    }

    func testSubRipWithoutIndexesOrWithDots() {
        XCTAssertEqual(cues("00:00:01.000 --> 00:00:02.000\nNo index\n"),
                       [Cue(start: 1, end: 2, text: "No index", speaker: nil)])
    }

    func testAByteOrderMarkBeforeTheFirstCueIsIgnored() {
        XCTAssertEqual(cues("\u{FEFF}00:00:01,000 --> 00:00:02,000\nHi\n")?.map(\.text), ["Hi"])
    }

    func testCuesWithNoTextAreDropped() {
        XCTAssertEqual(cues("WEBVTT\n\n00:01.000 --> 00:02.000\n<c></c>\n\n00:03.000 --> 00:04.000\nKept\n")?.map(\.text),
                       ["Kept"])
    }

    func testFilesWeCannotReadAreNil() {
        XCTAssertNil(cues(#"{"segments": []}"#), "JSON")
        XCTAssertNil(cues("<html><body>Transcript</body></html>"))
        XCTAssertNil(cues("WEBVTT\n\n"), "a header with no cues")
        XCTAssertNil(TranscriptParser.cues(from: Data([0xFF, 0xFE, 0x00])))
    }
}

/// Stored transcripts and search across them.
final class TranscriptStoreTests: XCTestCase {
    private var library: Library!
    private var podcast: Int64!
    private let now = Date(timeIntervalSince1970: 1_800_000_000)

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
        podcast = try library.addPodcast(feedURL: URL(string: "https://x.test/feed.xml")!, title: "Show")
    }

    @discardableResult
    private func episode(_ guid: String, links: [TranscriptLink] = []) throws -> Int64 {
        let episode = ParsedEpisode(guid: guid, title: guid, summary: nil, audioURL: URL(string: "https://x.test/\(guid).mp3")!,
                                    audioType: nil, audioLength: nil, duration: nil, publishedAt: now, artworkURL: nil,
                                    transcripts: links)
        try library.apply(ParsedFeed(title: "Show", author: nil, episodes: [episode]), to: podcast,
                          validators: Validators(), at: now)
        return try library.episodes(podcastID: podcast).first { $0.guid == guid }!.id
    }

    func testATranscriptIsStoredInTimeOrderAndReplacedWhole() throws {
        let id = try episode("a")
        XCTAssertNil(try library.transcript(episodeID: id))
        try library.saveTranscript([Cue(start: 5, end: 6, text: "later", speaker: nil),
                                    Cue(start: 1, end: 2, text: "first", speaker: "Bo")],
                                   episodeID: id, source: .publisher, at: now)
        XCTAssertEqual(try library.transcript(episodeID: id),
                       Transcript(episodeID: id, source: .publisher, cues: [
                           Cue(start: 1, end: 2, text: "first", speaker: "Bo"),
                           Cue(start: 5, end: 6, text: "later", speaker: nil),
                       ]))
        try library.saveTranscript([Cue(start: 0, end: 1, text: "redone", speaker: nil)],
                                   episodeID: id, source: .onDevice, at: now)
        XCTAssertEqual(try library.transcript(episodeID: id)?.cues.map(\.text), ["redone"])
        XCTAssertEqual(try library.transcript(episodeID: id)?.source, .onDevice)
        XCTAssertEqual(try library.searchTranscripts("later"), [], "the old cues left the index")
    }

    func testSearchFindsCuesAcrossEpisodes() throws {
        let a = try episode("a"), b = try episode("b")
        try library.saveTranscript([Cue(start: 10, end: 12, text: "The telescope arrived", speaker: nil)],
                                   episodeID: a, source: .publisher, at: now)
        try library.saveTranscript([Cue(start: 3, end: 4, text: "Telescopes for beginners", speaker: nil),
                                    Cue(start: 9, end: 9.5, text: "Nothing here", speaker: nil)],
                                   episodeID: b, source: .onDevice, at: now)
        let hits = try library.searchTranscripts("telescope")
        XCTAssertEqual(Set(hits), [TranscriptHit(episodeID: a, start: 10, text: "The telescope arrived"),
                                   TranscriptHit(episodeID: b, start: 3, text: "Telescopes for beginners")],
                       "the last word matches as a prefix")
        XCTAssertEqual(try library.searchTranscripts("TELESCOPE arrived").map(\.episodeID), [a], "every word must match")
    }

    func testSearchIgnoresAccentsAndCase() throws {
        let id = try episode("a")
        try library.saveTranscript([Cue(start: 0, end: 1, text: "Café culture", speaker: nil)],
                                   episodeID: id, source: .publisher, at: now)
        XCTAssertEqual(try library.searchTranscripts("cafe").count, 1)
    }

    func testSearchTreatsQuerySyntaxAsText() throws {
        let id = try episode("a")
        try library.saveTranscript([Cue(start: 0, end: 1, text: "rock AND roll \"live\" NOT dead", speaker: nil)],
                                   episodeID: id, source: .publisher, at: now)
        for query in ["\"live", "AND", "NOT dead", "roll*", "(rock", "live)", "col:umn", "^rock", "-", "rock -roll"] {
            XCTAssertNoThrow(try library.searchTranscripts(query), query)
        }
        XCTAssertEqual(try library.searchTranscripts("NOT dead").count, 1, "NOT is a word, not an operator")
        XCTAssertEqual(try library.searchTranscripts("").count, 0)
        XCTAssertEqual(try library.searchTranscripts("  \" ").count, 0)
    }

    func testUnsubscribingRemovesTranscriptsFromSearch() throws {
        let id = try episode("a")
        try library.saveTranscript([Cue(start: 0, end: 1, text: "orphan words", speaker: nil)],
                                   episodeID: id, source: .publisher, at: now)
        XCTAssertEqual(try library.searchTranscripts("orphan").count, 1)
        try library.remove(podcastID: podcast)
        XCTAssertEqual(try library.searchTranscripts("orphan"), [])
    }
}

/// Fetching a publisher transcript for one episode.
final class TranscriptFetcherTests: XCTestCase {
    private var http: FakeHTTP!
    private var library: Library!
    private var fetcher: TranscriptFetcher!
    private let now = Date(timeIntervalSince1970: 1_800_000_000)
    private let vtt = "WEBVTT\n\n00:01.000 --> 00:02.000\nfrom vtt\n"
    private let srt = "1\n00:00:01,000 --> 00:00:02,000\nfrom srt\n"

    override func setUpWithError() throws {
        http = FakeHTTP()
        library = try Library(database: Database(path: ":memory:"))
        let now = self.now
        fetcher = TranscriptFetcher(library: library, client: http, now: { now })
    }

    private func link(_ name: String, _ type: String) -> TranscriptLink {
        TranscriptLink(url: URL(string: "https://x.test/\(name)")!, type: type, language: nil)
    }

    private func episode(_ links: [TranscriptLink]) throws -> Episode {
        let podcast = try library.addPodcast(feedURL: URL(string: "https://x.test/feed.xml")!, title: "Show")
        let parsed = ParsedEpisode(guid: "e", title: "e", summary: nil, audioURL: URL(string: "https://x.test/e.mp3")!,
                                   audioType: nil, audioLength: nil, duration: nil, publishedAt: now, artworkURL: nil,
                                   transcripts: links)
        try library.apply(ParsedFeed(title: "Show", author: nil, episodes: [parsed]), to: podcast,
                          validators: Validators(), at: now)
        return try library.episodes(podcastID: podcast)[0]
    }

    func testPrefersVTTThenSRTAndSkipsTypesItCannotRead() async throws {
        let episode = try episode([link("t.json", "application/json"), link("t.srt", "application/x-subrip"),
                                   link("t.html", "text/html"), link("t.vtt", "text/vtt")])
        http.serve(URL(string: "https://x.test/t.vtt")!, body: vtt)
        http.serve(URL(string: "https://x.test/t.srt")!, body: srt)
        let fetched = try await fetcher.fetch(episode)
        XCTAssertTrue(fetched)
        XCTAssertEqual(http.requests.map(\.url.lastPathComponent), ["t.vtt"])
        XCTAssertEqual(try library.transcript(episodeID: episode.id),
                       Transcript(episodeID: episode.id, source: .publisher,
                                  cues: [Cue(start: 1, end: 2, text: "from vtt", speaker: nil)]))
    }

    func testFallsBackWhenALinkFailsOrDoesNotParse() async throws {
        let episode = try episode([link("gone.vtt", "text/vtt"), link("lying.vtt", "text/vtt"), link("t.srt", "application/srt")])
        http.serve(URL(string: "https://x.test/gone.vtt")!, status: 404, body: vtt)
        http.serve(URL(string: "https://x.test/lying.vtt")!, body: "<html>not really</html>")
        http.serve(URL(string: "https://x.test/t.srt")!, body: srt)
        let fetched = try await fetcher.fetch(episode)
        XCTAssertTrue(fetched)
        XCTAssertEqual(try library.transcript(episodeID: episode.id)?.cues.map(\.text), ["from srt"])
    }

    func testTheDeclaredTypeIsNotTrusted() async throws {
        let episode = try episode([link("t.txt", "application/srt")])
        http.serve(URL(string: "https://x.test/t.txt")!, body: vtt)
        let fetched = try await fetcher.fetch(episode)
        XCTAssertTrue(fetched)
        XCTAssertEqual(try library.transcript(episodeID: episode.id)?.cues.map(\.text), ["from vtt"])
    }

    func testNothingUsableStoresNothing() async throws {
        let episode = try episode([link("t.json", "application/json"), link("gone.vtt", "text/vtt")])
        http.fail(URL(string: "https://x.test/gone.vtt")!, URLError(.timedOut))
        let fetched = try await fetcher.fetch(episode)
        XCTAssertFalse(fetched)
        XCTAssertNil(try library.transcript(episodeID: episode.id))
        XCTAssertEqual(http.requests.map(\.url.lastPathComponent), ["gone.vtt"])
    }
}
