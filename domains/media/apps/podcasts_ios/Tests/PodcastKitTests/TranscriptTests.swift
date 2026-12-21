import XCTest
@testable import PodcastKit

/// Reading VTT and SRT: blocks of a timing line and text. Headers, notes and
/// styles have no timing line, so nothing tells the two formats apart.
final class TranscriptParserTests: XCTestCase {
    private func cues(_ text: String) -> [Cue]? { TranscriptParser.cues(from: Data(text.utf8)) }
    private func text(_ cueText: String) -> String? { cues("00:01.000 --> 00:02.000\n\(cueText)\n")?.first?.text }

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
            Cue(start: 62.25, end: 63, text: "Short stamps"),
        ])
    }

    func testSubRip() {
        let srt = "1\r\n00:00:01,000 --> 00:00:02,000\r\n<i>First</i>\r\nline\r\n\r\n"
            + "2\r\n01:00:00,500 --> 01:00:01,000\r\n{\\an8}Second\r\n"
        XCTAssertEqual(cues(srt), [Cue(start: 1, end: 2, text: "First line"), Cue(start: 3600.5, end: 3601, text: "Second")])
    }

    func testOldMacLineEndings() {
        XCTAssertEqual(cues("00:01.000 --> 00:02.000\rHi\r\r00:03.000 --> 00:04.000\rThere\r")?.map(\.text), ["Hi", "There"])
    }

    func testSubRipWithoutIndexesOrWithDots() {
        XCTAssertEqual(cues("00:00:01.000 --> 00:00:02.000\nNo index\n"), [Cue(start: 1, end: 2, text: "No index")])
    }

    func testABlankLineHoldingSpacesStillEndsACue() {
        XCTAssertEqual(cues("WEBVTT\n\n00:01.000 --> 00:02.000\nOne\n \t\n00:03.000 --> 00:04.000\nTwo\n")?.map(\.text),
                       ["One", "Two"])
    }

    func testATimingLineStartsACueWithoutABlankLine() {
        let srt = "1\n00:00:01,000 --> 00:00:02,000\nHello\n2\n00:00:03,000 --> 00:00:04,000\nWorld\n"
        XCTAssertEqual(cues(srt), [Cue(start: 1, end: 2, text: "Hello"), Cue(start: 3, end: 4, text: "World")])
        let unnumbered = "00:01.000 --> 00:02.000\nHello\nLine 2\n00:03.000 --> 00:04.000\n2\n00:05.000 --> 00:06.000\nend\n"
        XCTAssertEqual(cues(unnumbered)?.map(\.text), ["Hello Line 2", "2", "end"],
                       "a bare number is an index only after a cue's text")
    }

    func testAnUnnumberedCueKeepsATrailingNumber() {
        XCTAssertEqual(cues("00:01.000 --> 00:02.000\nThe answer is\n42\n00:03.000 --> 00:04.000\nnext\n")?.map(\.text),
                       ["The answer is 42", "next"])
        XCTAssertEqual(cues("00:01.000 --> 00:02.000\nThe answer\nis\n42\n00:03.000 --> 00:04.000\nnext\n")?.map(\.text),
                       ["The answer is 42", "next"], "however many lines come first")
        XCTAssertEqual(cues("1\n00:01.000 --> 00:02.000\n7\n00:03.000 --> 00:04.000\nnext\n")?.map(\.text),
                       ["7", "next"], "a numbered cue's only line is its text")
    }

    func testTabsAroundTheArrow() {
        XCTAssertEqual(cues("WEBVTT\n\n00:01.000\t-->\t00:02.000\tline:0\nOne\n")?.map(\.end), [2])
    }

    func testOnlyTheFirstTwoLinesOfABlockCanBeItsTiming() {
        XCTAssertNil(cues("a\nb\n00:01.000 --> 00:02.000\nx\n"))
    }

    func testTimestampsMustBeNumbers() {
        XCTAssertNil(cues("nan:00 --> inf:00\nx\n"))
        XCTAssertNil(cues("1:2:3:4.000 --> 00:02.000\nx\n"))
        XCTAssertNil(cues("5 --> 6\nx\n"), "minutes and seconds at least")
        XCTAssertNil(cues("00:01.000 --> 00:02.000 --> 00:03.000\nx\n"))
    }

    func testEntitiesAreDecodedOnce() {
        XCTAssertEqual(text("It&#8217;s &#x2019;ok &#X2019;"), "It’s ’ok ’")
        XCTAssertEqual(text("a&nbsp;b &lt;c&gt; &quot;d&quot; &#39;e&apos;"), "a b <c> \"d\" 'e'")
        XCTAssertEqual(text("write &amp;lt;b&amp;gt;"), "write &lt;b&gt;")
        XCTAssertEqual(text("left&lrm;to&rlm;right"), "lefttoright", "direction marks are invisible")
        XCTAssertEqual(text("&bogus; &#xZZ; &#1114112;"), "&bogus; &#xZZ; &#1114112;")
        XCTAssertEqual(text("a&#0;b &#x1B;c"), "a&#0;b &#x1B;c", "SQLite would end the text at a NUL")
    }

    func testOnlyTagsAreStripped() {
        XCTAssertEqual(text("if x < 5 and y > 3"), "if x < 5 and y > 3")
        XCTAssertEqual(text("if a<b and c>d ok"), "if a<b and c>d ok")
        XCTAssertEqual(text("<font color=\"red\">red</font> <u>u</u> <lang en>en</lang>"), "red u en")
        XCTAssertEqual(text("<b>bold</b> <i.x>it</i> <ruby>a<rt>b</rt></ruby>"), "bold it ab")
    }

    func testWhitespaceIsCollapsed() {
        XCTAssertEqual(text("  a\t  b "), "a b")
    }

    func testSpeakers() {
        XCTAssertEqual(cues("00:01.000 --> 00:02.000\n<v.host Alice >Hi\n"), [Cue(start: 1, end: 2, text: "Hi", speaker: "Alice")])
        XCTAssertEqual(cues("00:01.000 --> 00:02.000\n<v Bo &amp; Al>Hi\n")?.first?.speaker, "Bo & Al")
        XCTAssertEqual(cues("00:01.000 --> 00:02.000\n<v Alice>Hi</v>\n<v Alice>again</v>\n")?.first?.speaker, "Alice")
        let two = cues("00:01.000 --> 00:02.000\n<v Alice>Hi</v>\n<v Bob>Hey</v>\n")?.first
        XCTAssertEqual(two, Cue(start: 1, end: 2, text: "Hi Hey"), "nobody is credited with another's words")
    }

    func testAByteOrderMarkBeforeTheFirstCueIsIgnored() {
        XCTAssertEqual(cues("\u{FEFF}00:00:01,000 --> 00:00:02,000\nHi\n")?.map(\.text), ["Hi"])
    }

    func testUTF16WithAByteOrderMark() {
        let srt = "1\r\n00:00:01,000 --> 00:00:02,000\r\nWide\r\n"
        let little = Data([0xFF, 0xFE]) + srt.data(using: .utf16LittleEndian)!
        let big = Data([0xFE, 0xFF]) + srt.data(using: .utf16BigEndian)!
        XCTAssertEqual(TranscriptParser.cues(from: little)?.map(\.text), ["Wide"])
        XCTAssertEqual(TranscriptParser.cues(from: big)?.map(\.text), ["Wide"])
    }

    func testCuesWithNoTextAreDropped() {
        XCTAssertEqual(cues("WEBVTT\n\n00:01.000 --> 00:02.000\n<c></c>\n\n00:03.000 --> 00:04.000\nKept\n")?.map(\.text),
                       ["Kept"])
    }

    func testFilesWeCannotReadAreNil() {
        XCTAssertNil(cues(#"{"segments": []}"#), "JSON")
        XCTAssertNil(cues("<html><body>Transcript <!-- note --> here</body></html>"))
        XCTAssertNil(cues("WEBVTT\n\n"), "a header with no cues")
        XCTAssertNil(TranscriptParser.cues(from: Data([0xFF, 0xFE, 0x00])))
    }
}

/// Finding the cue that playback is in.
final class CueAtTimeTests: XCTestCase {
    func testTheLatestCueToHaveStartedIsCurrent() {
        let transcript = Transcript(episodeID: 1, source: .publisher, cues: [
            Cue(start: 1, end: 2, text: "a"), Cue(start: 4, end: 6, text: "b"), Cue(start: 5, end: 7, text: "c"),
            Cue(start: 9, end: 10, text: "d"),
        ])
        XCTAssertNil(transcript.cueIndex(at: 0.5), "before the first")
        XCTAssertEqual(transcript.cueIndex(at: 1), 0)
        XCTAssertEqual(transcript.cueIndex(at: 3), 0, "a gap keeps the last cue")
        XCTAssertEqual(transcript.cueIndex(at: 4), 1)
        XCTAssertEqual(transcript.cueIndex(at: 5.5), 2, "an overlap moves on")
        XCTAssertEqual(transcript.cueIndex(at: 100), 3)
        XCTAssertNil(Transcript(episodeID: 1, source: .publisher, cues: []).cueIndex(at: 1))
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

    private func episode(_ guid: String) throws -> Int64 {
        let episode = ParsedEpisode(guid: guid, title: "Episode \(guid)", summary: nil,
                                    audioURL: URL(string: "https://x.test/\(guid).mp3")!, audioType: nil, audioLength: nil,
                                    duration: nil, publishedAt: now, artworkURL: nil, transcripts: [])
        try library.apply(ParsedFeed(title: "Show", author: nil, episodes: [episode]), to: podcast,
                          validators: Validators(), at: now)
        return try library.episodes(podcastID: podcast).first { $0.guid == guid }!.id
    }

    private func save(_ texts: [String], to id: Int64, source: TranscriptSource = .publisher) throws {
        try library.saveTranscript(texts.enumerated().map { Cue(start: Double($0), end: Double($0) + 1, text: $1) },
                                   episodeID: id, source: source)
    }

    func testATranscriptIsStoredInTimeOrderAndReplacedWhole() throws {
        let id = try episode("a")
        XCTAssertNil(try library.transcript(episodeID: id))
        XCTAssertNil(try library.transcriptSource(episodeID: id))
        try library.saveTranscript([Cue(start: 5, end: 6, text: "later"), Cue(start: 1, end: 2, text: "first", speaker: "Bo")],
                                   episodeID: id, source: .onDevice)
        XCTAssertEqual(try library.transcript(episodeID: id),
                       Transcript(episodeID: id, source: .onDevice,
                                  cues: [Cue(start: 1, end: 2, text: "first", speaker: "Bo"), Cue(start: 5, end: 6, text: "later")]))
        XCTAssertEqual(try library.transcriptSource(episodeID: id), .onDevice)
        try save(["redone"], to: id, source: .publisher)
        XCTAssertEqual(try library.transcript(episodeID: id)?.cues.map(\.text), ["redone"])
        XCTAssertEqual(try library.transcriptSource(episodeID: id), .publisher)
        XCTAssertEqual(try library.searchTranscripts("later"), [], "the old cues left the index")
    }

    func testATranscriptReplacesOneFromTheSameSource() throws {
        let id = try episode("a")
        for source in [TranscriptSource.publisher, .onDevice] {
            try save(["old"], to: id, source: source)
            try save(["new"], to: id, source: source)
            XCTAssertEqual(try library.transcript(episodeID: id)?.cues.map(\.text), ["new"], "\(source)")
        }
    }

    func testSearchFindsCuesAcrossEpisodesWithTheirTitles() throws {
        let a = try episode("a"), b = try episode("b")
        try library.saveTranscript([Cue(start: 10, end: 12, text: "The telescope arrived")], episodeID: a, source: .publisher)
        try library.saveTranscript([Cue(start: 3, end: 4, text: "Telescopes for beginners"), Cue(start: 9, end: 9.5, text: "Nothing")],
                                   episodeID: b, source: .onDevice)
        let hits = try library.searchTranscripts("telescope")
        XCTAssertEqual(Set(hits), [
            TranscriptHit(episodeID: a, podcastID: podcast, episodeTitle: "Episode a", podcastTitle: "Show", start: 10,
                          text: "The telescope arrived"),
            TranscriptHit(episodeID: b, podcastID: podcast, episodeTitle: "Episode b", podcastTitle: "Show", start: 3,
                          text: "Telescopes for beginners"),
        ], "the last word matches as a prefix")
        XCTAssertEqual(hits.count, 2)
        XCTAssertEqual(try library.searchTranscripts("TELESCOPE arrived").map(\.episodeID), [a], "every word must match")
        XCTAssertEqual(try library.searchTranscripts("telescope", limit: 1).count, 1)
    }

    func testTheBestMatchComesFirst() throws {
        try save(["a long line that mentions the telescope only once among very many other words", "telescope telescope"],
                 to: try episode("a"))
        XCTAssertEqual(try library.searchTranscripts("telescope").first?.text, "telescope telescope")
    }

    func testShortLastWordsMatchWholeWordsOnly() throws {
        try save(["a theory of tea", "ab"], to: try episode("a"))
        XCTAssertEqual(try library.searchTranscripts("th").count, 0, "two letters do not scan every word starting th")
        XCTAssertEqual(try library.searchTranscripts("ab").count, 1)
        XCTAssertEqual(try library.searchTranscripts("the").count, 1, "three do")
        XCTAssertEqual(try library.searchTranscripts("theo").count, 1)
    }

    func testNumbersAreSearchable() throws {
        try save(["42 tips"], to: try episode("a"))
        XCTAssertEqual(try library.searchTranscripts("42").count, 1)
    }

    func testSearchIgnoresAccentsAndCase() throws {
        try save(["Café culture"], to: try episode("a"))
        XCTAssertEqual(try library.searchTranscripts("CAFE").count, 1)
    }

    func testQuerySyntaxIsOnlyText() throws {
        try save(["rock AND roll live NOT dead"], to: try episode("a"))
        let expected = ["\"live": 1, "AND": 1, "NOT dead": 1, "roll*": 1, "(rock": 1, "live)": 1, "rock -roll": 1, "^rock": 1,
                        "col:umn": 0, "NEAR(rock": 0, "-": 0, "": 0, "  \" ": 0, "hello\u{0}x": 0, "rock\u{0}": 1]
        for (query, count) in expected {
            XCTAssertEqual(try library.searchTranscripts(query).count, count, query.debugDescription)
        }
    }

    func testEpisodeSearchGivesOneResultPerEpisodeWithItsBestLines() throws {
        let a = try episode("a"), b = try episode("b")
        try save(["star one", "star star", "nothing", "star two"], to: a)
        try save(["star star star star"], to: b)
        let found = try library.searchEpisodes("star")
        XCTAssertEqual(found.map(\.episodeID), [a, b], "more matching lines outrank a better line")
        guard found.count == 2 else { return }
        XCTAssertEqual(found[0].count, 3)
        XCTAssertEqual(found[0].lines.map(\.text), ["star star", "star one"], "the two best lines, best first, ties in time order")
        XCTAssertEqual(found[0].episodeTitle, "Episode a")
        XCTAssertEqual(found[0].podcastTitle, "Show")
        XCTAssertEqual(found[1].count, 1)
        XCTAssertEqual(found[1].lines.map(\.start), [0], "a line plays from its start")
        XCTAssertEqual(try library.searchEpisodes("star", lines: 1)[0].lines.count, 1)
        XCTAssertEqual(try library.searchEpisodes("star", limit: 1).map(\.episodeID), [a])
    }

    func testEpisodesWithAsManyMatchesRankByTheirBestLine() throws {
        let a = try episode("a"), b = try episode("b")
        try save(["a long line that mentions the telescope only once among very many other words"], to: a)
        try save(["telescope telescope"], to: b)
        XCTAssertEqual(try library.searchEpisodes("telescope").map(\.episodeID), [b, a])
    }

    func testEpisodesWithAsManyMatchesRankByTheBestLineNotTheWorst() throws {
        let a = try episode("a"), b = try episode("b")
        try save(["telescope telescope", "a long line that mentions the telescope only once among very many other words"], to: a)
        try save(["a telescope here", "a telescope there"], to: b)
        XCTAssertEqual(try library.searchEpisodes("telescope").map(\.episodeID), [a, b])
    }

    func testEpisodeSearchCanBeScopedToOnePodcast() throws {
        let here = try episode("a")
        try save(["comet"], to: here)
        let mine = podcast!
        podcast = try library.addPodcast(feedURL: URL(string: "https://x.test/other.xml")!, title: "Other")
        let there = try episode("b")
        try save(["comet comet"], to: there)
        XCTAssertEqual(try library.searchEpisodes("comet").map(\.episodeID), [there, here])
        XCTAssertEqual(try library.searchEpisodes("comet", podcastID: mine).map(\.episodeID), [here])
        XCTAssertEqual(try library.searchEpisodes("comet", podcastID: podcast).map(\.episodeID), [there])
        XCTAssertEqual(try library.searchEpisodes("", podcastID: mine), [])
    }

    /// The index holds words by cue id, and ids are reused: words left
    /// behind would match whatever cue gets the id next.
    func testRemovedCuesLeaveTheIndex() throws {
        try save(["orphan words"], to: try episode("a"))
        XCTAssertEqual(try library.searchTranscripts("orphan").count, 1)
        _ = try library.remove(podcastID: podcast)
        podcast = try library.addPodcast(feedURL: URL(string: "https://x.test/other.xml")!, title: "Other")
        try save(["fresh"], to: try episode("b"))
        XCTAssertEqual(try library.searchTranscripts("orphan"), [])
        XCTAssertEqual(try library.searchTranscripts("fresh").count, 1)
    }
}

/// Fetching a publisher transcript. The declared type picks which links to
/// try and in what order; the file's content decides how it is read.
final class TranscriptFetcherTests: XCTestCase {
    private let http = FakeHTTP()
    private var fetcher: TranscriptFetcher { TranscriptFetcher(client: http) }
    private let vtt = "WEBVTT\n\n00:01.000 --> 00:02.000\nfrom vtt\n"
    private let srt = "1\n00:00:01,000 --> 00:00:02,000\nfrom srt\n"

    private func link(_ name: String, _ type: String) -> TranscriptLink {
        TranscriptLink(url: URL(string: "https://x.test/\(name)")!, type: type, language: nil)
    }

    private func serve(_ name: String, status: Int = 200, _ body: String) {
        http.serve(URL(string: "https://x.test/\(name)")!, status: status, body: body)
    }

    func testPrefersVTTThenSRTAndSkipsTypesItCannotRead() async throws {
        serve("t.vtt", vtt)
        serve("t.srt", srt)
        serve("t.json", vtt)
        let cues = try await fetcher.fetch([link("t.json", "application/json"), link("t.srt", "application/x-subrip"),
                                            link("t.html", "text/html"), link("t.vtt", "text/vtt")])
        XCTAssertEqual(cues, [Cue(start: 1, end: 2, text: "from vtt")])
        XCTAssertEqual(http.requests.map(\.url.lastPathComponent), ["t.vtt"])
    }

    func testTypesAreMatchedWithoutCaseOrParameters() async throws {
        serve("a.vtt", vtt)
        serve("b.vtt", vtt)
        let first = try await fetcher.fetch([link("a.vtt", "Text/VTT")])
        let second = try await fetcher.fetch([link("b.vtt", " text/vtt ; charset=utf-8")])
        XCTAssertNotNil(first)
        XCTAssertNotNil(second)
    }

    func testAnEmptyTypeIsSkipped() async throws {
        let cues = try await fetcher.fetch([link("a", ""), link("b", ";")])
        XCTAssertNil(cues)
        XCTAssertTrue(http.requests.isEmpty)
    }

    func testFallsBackWhenALinkFailsOrDoesNotParse() async throws {
        serve("gone.vtt", status: 404, vtt)
        serve("lying.vtt", "<html>not really</html>")
        serve("t.srt", srt)
        let cues = try await fetcher.fetch([link("gone.vtt", "text/vtt"), link("lying.vtt", "text/vtt"),
                                            link("t.srt", "application/srt")])
        XCTAssertEqual(cues?.map(\.text), ["from srt"])
    }

    func testAmongLinksOfOneTypeTheFeedsOrderWins() async throws {
        serve("en.vtt", vtt)
        serve("fr.vtt", vtt.replacingOccurrences(of: "from vtt", with: "en français"))
        let cues = try await fetcher.fetch([link("fr.vtt", "text/vtt"), link("en.vtt", "text/vtt")])
        XCTAssertEqual(cues?.map(\.text), ["en français"])
        XCTAssertEqual(http.requests.map(\.url.lastPathComponent), ["fr.vtt"])
    }

    func testTheDeclaredTypeIsNotTrusted() async throws {
        serve("t.txt", vtt)
        let cues = try await fetcher.fetch([link("t.txt", "application/srt")])
        XCTAssertEqual(cues?.map(\.text), ["from vtt"])
    }

    func testNothingReadableIsNil() async throws {
        serve("t.vtt", status: 410, "")
        let cues = try await fetcher.fetch([link("t.json", "application/json"), link("t.vtt", "text/vtt")])
        XCTAssertNil(cues)
    }

    /// Offline is not "no transcript": the caller would otherwise transcribe
    /// on the device what the publisher has.
    func testANetworkFailureThrowsWhenNothingElseWorked() async throws {
        http.fail(URL(string: "https://x.test/a.vtt")!, URLError(.notConnectedToInternet))
        serve("b.vtt", status: 404, "")
        do {
            _ = try await fetcher.fetch([link("a.vtt", "text/vtt"), link("b.vtt", "text/vtt")])
            XCTFail("expected a throw")
        } catch {
            XCTAssertEqual((error as? URLError)?.code, .notConnectedToInternet)
        }
        serve("b.vtt", vtt)
        let cues = try await fetcher.fetch([link("a.vtt", "text/vtt"), link("b.vtt", "text/vtt")])
        XCTAssertEqual(cues?.map(\.text), ["from vtt"], "another link that works wins")
    }

    func testCancellationStopsTrying() async throws {
        serve("a.vtt", vtt)
        let fetcher = self.fetcher, links = [link("a.vtt", "text/vtt")]
        let task = Task {
            withUnsafeCurrentTask { $0?.cancel() }
            return try await fetcher.fetch(links)
        }
        do {
            _ = try await task.value
            XCTFail("expected cancellation")
        } catch is CancellationError {}
        XCTAssertTrue(http.requests.isEmpty)
    }
}

/// What the app opens: a stored transcript, else the publisher's.
final class TranscriptsTests: XCTestCase {
    private let http = FakeHTTP()
    private var library: Library!
    private var transcripts: Transcripts!
    private let now = Date(timeIntervalSince1970: 1_800_000_000)
    private let vtt = "WEBVTT\n\n00:05.000 --> 00:06.000\nsecond\n\n00:01.000 --> 00:02.000\nfirst\n"

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
        transcripts = Transcripts(library: library, client: http)
    }

    private func episodes(_ links: [String: String?]) throws -> [Episode] {
        let podcast = try library.addPodcast(feedURL: URL(string: "https://x.test/feed.xml")!, title: "Show")
        let parsed = links.keys.sorted().map { guid in
            ParsedEpisode(guid: guid, title: guid, summary: nil, audioURL: URL(string: "https://x.test/\(guid).mp3")!,
                          audioType: nil, audioLength: nil, duration: nil, publishedAt: now, artworkURL: nil,
                          transcripts: links[guid]!.map { [TranscriptLink(url: URL(string: "https://x.test/\($0)")!, type: "text/vtt", language: nil)] } ?? [])
        }
        try library.apply(ParsedFeed(title: "Show", author: nil, episodes: parsed), to: podcast, validators: Validators(), at: now)
        return try library.episodes(podcastID: podcast).sorted { $0.guid < $1.guid }
    }

    func testAStoredPublisherTranscriptNeedsNoNetwork() async throws {
        let episode = try episodes(["a": "a.vtt"])[0]
        try library.saveTranscript([Cue(start: 0, end: 1, text: "mine")], episodeID: episode.id, source: .publisher)
        let loaded = try await transcripts.load(episode)
        XCTAssertEqual(loaded?.cues.map(\.text), ["mine"])
        XCTAssertTrue(http.requests.isEmpty)
    }

    func testThePublishersIsFetchedOnceAndKeptInTimeOrder() async throws {
        let episode = try episodes(["a": "a.vtt"])[0]
        http.serve(URL(string: "https://x.test/a.vtt")!, body: vtt)
        let loaded = try await transcripts.load(episode)
        XCTAssertEqual(loaded?.source, .publisher)
        XCTAssertEqual(loaded?.cues.map(\.text), ["first", "second"])
        let again = try await transcripts.load(episode)
        XCTAssertEqual(again, loaded)
        XCTAssertEqual(http.requests.count, 1)
    }

    /// The episode open in the player predates the refresh that added its
    /// transcript link.
    func testLoadReadsTheEpisodesCurrentLinks() async throws {
        let stale = try episodes(["a": nil])[0]
        let podcast = stale.podcastID
        let link = TranscriptLink(url: URL(string: "https://x.test/a.vtt")!, type: "text/vtt", language: nil)
        try library.apply(ParsedFeed(title: "Show", author: nil, episodes: [
            ParsedEpisode(guid: "a", title: "a", summary: nil, audioURL: stale.audioURL, audioType: nil, audioLength: nil,
                          duration: nil, publishedAt: now, artworkURL: nil, transcripts: [link]),
        ]), to: podcast, validators: Validators(), at: now)
        http.serve(link.url, body: vtt)
        let loaded = try await transcripts.load(stale)
        XCTAssertEqual(loaded?.cues.count, 2)
    }

    func testPrefetchStopsWhenCancelled() async throws {
        let all = try episodes(["a": "a.vtt", "b": "b.vtt"])
        let transcripts = self.transcripts!
        let task = Task {
            withUnsafeCurrentTask { $0?.cancel() }
            try await transcripts.prefetch(all)
        }
        do {
            try await task.value
            XCTFail("expected cancellation")
        } catch is CancellationError {}
        XCTAssertTrue(http.requests.isEmpty)
    }

    func testNoPublisherTranscriptIsNil() async throws {
        let episode = try episodes(["a": nil])[0]
        let loaded = try await transcripts.load(episode)
        XCTAssertNil(loaded)
        XCTAssertNil(try library.transcriptSource(episodeID: episode.id))
    }

    func testPrefetchSkipsWhatIsStoredAndStopsWhenOffline() async throws {
        let all = try episodes(["a": "a.vtt", "b": "b.vtt", "c": "c.vtt", "d": "d.vtt", "e": "e.vtt"])
        try library.saveTranscript([Cue(start: 0, end: 1, text: "kept")], episodeID: all[0].id, source: .publisher)
        http.serve(URL(string: "https://x.test/b.vtt")!, body: vtt)
        http.fail(URL(string: "https://x.test/c.vtt")!, URLError(.cannotFindHost))
        http.fail(URL(string: "https://x.test/d.vtt")!, URLError(.notConnectedToInternet))
        do {
            try await transcripts.prefetch(all)
            XCTFail("expected a throw")
        } catch {
            XCTAssertEqual((error as? URLError)?.code, .notConnectedToInternet)
        }
        XCTAssertEqual(http.requests.map(\.url.lastPathComponent), ["b.vtt", "c.vtt", "d.vtt"],
                       "one dead host doesn't hold up the rest")
        XCTAssertEqual(try library.transcript(episodeID: all[0].id)?.cues.map(\.text), ["kept"])
        XCTAssertEqual(try library.transcriptSource(episodeID: all[1].id), .publisher)
    }

    // MARK: publisher wins

    func testAPublishersTranscriptReplacesOneMadeOnDevice() async throws {
        let episode = try episodes(["a": "a.vtt"])[0]
        try library.saveTranscript([Cue(start: 0, end: 1, text: "heard")], episodeID: episode.id, source: .onDevice)
        http.serve(URL(string: "https://x.test/a.vtt")!, body: vtt)
        let loaded = try await transcripts.load(episode)
        XCTAssertEqual(loaded?.source, .publisher)
        XCTAssertEqual(loaded?.cues.map(\.text), ["first", "second"])
    }

    func testOfflineAnOnDeviceTranscriptStillOpens() async throws {
        let episode = try episodes(["a": "a.vtt"])[0]
        try library.saveTranscript([Cue(start: 0, end: 1, text: "heard")], episodeID: episode.id, source: .onDevice)
        http.fail(URL(string: "https://x.test/a.vtt")!, URLError(.notConnectedToInternet))
        let loaded = try await transcripts.load(episode)
        XCTAssertEqual(loaded?.source, .onDevice)
        XCTAssertEqual(loaded?.cues.map(\.text), ["heard"])
    }

    func testCancelledWhileFetchingTheOnDeviceTranscriptIsNotReturned() async throws {
        let episode = try episodes(["a": "a.vtt"])[0]
        try library.saveTranscript([Cue(start: 0, end: 1, text: "heard")], episodeID: episode.id, source: .onDevice)
        http.fail(URL(string: "https://x.test/a.vtt")!, CancellationError())
        do {
            _ = try await transcripts.load(episode)
            XCTFail("expected cancellation")
        } catch is CancellationError {}
    }

    func testWithNoPublisherLinkAnOnDeviceTranscriptNeedsNoNetwork() async throws {
        let episode = try episodes(["a": nil])[0]
        try library.saveTranscript([Cue(start: 0, end: 1, text: "heard")], episodeID: episode.id, source: .onDevice)
        let loaded = try await transcripts.load(episode)
        XCTAssertEqual(loaded?.source, .onDevice)
        XCTAssertTrue(http.requests.isEmpty)
    }

    func testPrefetchReplacesOnDeviceTranscriptsWithThePublishers() async throws {
        let episode = try episodes(["a": "a.vtt"])[0]
        try library.saveTranscript([Cue(start: 0, end: 1, text: "heard")], episodeID: episode.id, source: .onDevice)
        http.serve(URL(string: "https://x.test/a.vtt")!, body: vtt)
        try await transcripts.prefetch([episode])
        XCTAssertEqual(try library.transcriptSource(episodeID: episode.id), .publisher)
    }

    func testAnOnDeviceTranscriptNeverReplacesThePublishers() throws {
        let episode = try episodes(["a": "a.vtt"])[0]
        try library.saveTranscript([Cue(start: 0, end: 1, text: "theirs")], episodeID: episode.id, source: .publisher)
        try library.saveTranscript([Cue(start: 0, end: 1, text: "heard")], episodeID: episode.id, source: .onDevice)
        XCTAssertEqual(try library.transcript(episodeID: episode.id)?.cues.map(\.text), ["theirs"])
    }

    // MARK: on device, on request

    private let file = URL(fileURLWithPath: "/downloads/a.mp3")

    func testTranscribingStoresWhatWasHeard() async throws {
        let episode = try episodes(["a": nil])[0]
        let transcriber = FakeTranscriber(cues: [Cue(start: 0, end: 2, text: "heard")])
        let made = try await transcripts.transcribe(episode, file: file, with: transcriber)
        XCTAssertEqual(transcriber.files, [file])
        XCTAssertEqual(made?.source, .onDevice)
        XCTAssertEqual(made?.cues.map(\.text), ["heard"])
        XCTAssertEqual(try library.transcript(episodeID: episode.id), made)
    }

    func testTranscribingPassesOnTheTranscribersProgress() async throws {
        let episode = try episodes(["a": nil])[0]
        let transcriber = FakeTranscriber(cues: [Cue(start: 0, end: 2, text: "heard")],
                                          reports: [.preparing(0.5), .transcribing(0.25), .transcribing(1)])
        let seen = Reports()
        _ = try await transcripts.transcribe(episode, file: file, with: transcriber) { seen.add($0) }
        XCTAssertEqual(seen.all, [.preparing(0.5), .transcribing(0.25), .transcribing(1)])
    }

    /// With transcripts deleted along with downloads, one finished after its
    /// download was deleted would undo that deletion.
    func testATranscriptFinishedAfterItsDownloadWasDeletedIsDropped() async throws {
        let episode = try episodes(["a": nil])[0]
        try library.setDeletesTranscriptsWithDownloads(true)
        try library.recordDownload(episodeID: episode.id, file: "a.mp3", bytes: 1, at: Date())
        let library = library!
        let transcriber = FakeTranscriber(cues: [Cue(start: 0, end: 2, text: "heard")]) {
            _ = try library.removeDownload(episodeID: episode.id)
        }
        let made = try await transcripts.transcribe(episode, file: file, with: transcriber)
        XCTAssertNil(made)
        XCTAssertNil(try library.transcriptSource(episodeID: episode.id))
    }

    /// Keeping transcripts means keeping one finished after its download went.
    func testWithTranscriptsKeptOneFinishedAfterItsDownloadWentIsKept() async throws {
        let episode = try episodes(["a": nil])[0]
        try library.recordDownload(episodeID: episode.id, file: "a.mp3", bytes: 1, at: Date())
        let library = library!
        let transcriber = FakeTranscriber(cues: [Cue(start: 0, end: 2, text: "heard")]) {
            _ = try library.removeDownload(episodeID: episode.id)
        }
        let made = try await transcripts.transcribe(episode, file: file, with: transcriber)
        XCTAssertEqual(made?.source, .onDevice)
    }

    /// An episode that's all music: nothing to keep, so asking again is
    /// still possible.
    func testHearingNothingStoresNothing() async throws {
        let episode = try episodes(["a": nil])[0]
        let made = try await transcripts.transcribe(episode, file: file, with: FakeTranscriber(cues: []))
        XCTAssertNil(made)
        XCTAssertNil(try library.transcriptSource(episodeID: episode.id))
    }

    func testAFailedTranscriptionStoresNothing() async throws {
        let episode = try episodes(["a": nil])[0]
        do {
            _ = try await transcripts.transcribe(episode, file: file, with: FakeTranscriber(cues: [], failing: [file]))
            XCTFail("expected a throw")
        } catch {}
        XCTAssertNil(try library.transcriptSource(episodeID: episode.id))
    }

    /// Leaving the transcript stops the run; what was heard so far is partial.
    func testACancelledTranscriptionStoresNothing() async throws {
        let episode = try episodes(["a": nil])[0]
        let transcriber = FakeTranscriber(cues: [Cue(start: 0, end: 2, text: "half")]) {
            withUnsafeCurrentTask { $0?.cancel() }
        }
        do {
            _ = try await transcripts.transcribe(episode, file: file, with: transcriber)
            XCTFail("expected a throw")
        } catch is CancellationError {}
        XCTAssertNil(try library.transcriptSource(episodeID: episode.id))
    }

    /// Speech that ends after the publisher's arrived gives way to it.
    func testAPublisherTranscriptThatLandsMidTranscriptionWins() async throws {
        let episode = try episodes(["a": nil])[0]
        let library = self.library!
        let transcriber = FakeTranscriber(cues: [Cue(start: 0, end: 2, text: "heard")]) {
            try library.saveTranscript([Cue(start: 0, end: 1, text: "theirs")], episodeID: episode.id, source: .publisher)
        }
        let made = try await transcripts.transcribe(episode, file: file, with: transcriber)
        XCTAssertEqual(made?.source, .publisher)
        XCTAssertEqual(made?.cues.map(\.text), ["theirs"])
    }
}

/// A speech result as a transcript line.
final class HeardCueTests: XCTestCase {
    func testAFinalPhraseIsALineTrimmed() {
        XCTAssertEqual(Cue(heard: " Hello there. \n", start: 1, end: 2.5, isFinal: true),
                       Cue(start: 1, end: 2.5, text: "Hello there."))
    }

    func testVolatileAndBlankResultsAreNotLines() {
        XCTAssertNil(Cue(heard: "Hello", start: 1, end: 2, isFinal: false))
        XCTAssertNil(Cue(heard: "  ", start: 1, end: 2, isFinal: true))
    }
}

final class FakeTranscriber: Transcriber, @unchecked Sendable {
    private let lock = NSLock()
    private let cues: [Cue]
    private let failing: Set<URL>
    private let during: () throws -> Void
    private let reports: [TranscribeProgress]
    private var heard: [URL] = []

    init(cues: [Cue], failing: Set<URL> = [], reports: [TranscribeProgress] = [], during: @escaping () throws -> Void = {}) {
        self.cues = cues
        self.failing = failing
        self.reports = reports
        self.during = during
    }

    var files: [URL] { lock.withLock { heard } }

    func cues(for file: URL, progress: @escaping @Sendable (TranscribeProgress) async -> Void) async throws -> [Cue] {
        lock.withLock { heard.append(file) }
        for report in reports { await progress(report) }
        try during()
        if failing.contains(file) { throw URLError(.cannotDecodeContentData) }
        return cues
    }
}

final class Reports: @unchecked Sendable {
    private let lock = NSLock()
    private var seen: [TranscribeProgress] = []
    func add(_ report: TranscribeProgress) { lock.withLock { seen.append(report) } }
    var all: [TranscribeProgress] { lock.withLock { seen } }
}

/// What the No Transcript screen offers.
final class TranscribeOfferTests: XCTestCase {
    private let file = URL(fileURLWithPath: "/tmp/episode.mp3")

    func testADownloadedEpisodeCanBeTranscribed() {
        XCTAssertEqual(TranscribeOffer(speech: true, file: file), .transcribe(file))
    }

    func testAnEpisodeNotDownloadedAsksForTheDownload() {
        XCTAssertEqual(TranscribeOffer(speech: true, file: nil), .download)
    }

    /// No download fixes a phone without speech recognition.
    func testWithoutSpeechNothingIsOffered() {
        XCTAssertEqual(TranscribeOffer(speech: false, file: file), .none)
        XCTAssertEqual(TranscribeOffer(speech: false, file: nil), .none)
    }
}
