import XCTest
@testable import PodcastKit

final class FeedParserTests: XCTestCase {
    private func parse(_ xml: String) throws -> ParsedFeed {
        try FeedParser.parse(Data(xml.utf8))
    }

    // MARK: corpus

    func testCorpusEpisodeCounts() throws {
        for (name, xml) in [("npr", FixtureFeeds.npr), ("podnews", FixtureFeeds.podnews),
                            ("buzzsprout", FixtureFeeds.buzzsprout), ("libsyn", FixtureFeeds.libsyn),
                            ("prx", FixtureFeeds.prx)] {
            let feed = try parse(xml)
            XCTAssertEqual(feed.episodes.count, 3, name)
            XCTAssertFalse(feed.title.isEmpty, name)
            XCTAssertNotNil(feed.artworkURL, name)
            for e in feed.episodes {
                XCTAssertFalse(e.guid.isEmpty, "\(name): \(e.title)")
                XCTAssertNotNil(e.duration, "\(name): \(e.title)")
                XCTAssertNotNil(e.publishedAt, "\(name): \(e.title)")
            }
        }
    }

    func testNPRChannelIsNotConfusedWithItsImageBlock() throws {
        let feed = try parse(FixtureFeeds.npr)
        XCTAssertEqual(feed.title, "Planet Money")
        XCTAssertEqual(feed.artworkURL?.absoluteString,
                       "https://media.npr.org/assets/img/2022/10/24/pm_new_tile_2022_sq-e543deddd0a46a98be481b46e6a72efa6b52236f.jpg?s=1400&c=66&f=jpg")
    }

    func testNPREpisodeTitleIsTrimmedAndEntitiesDecoded() throws {
        let e = try parse(FixtureFeeds.npr).episodes[0]
        XCTAssertEqual(e.title, "How Warren Buffett actually got rich")
        XCTAssertEqual(e.guid, "2ab426e3-9157-494d-b6b7-8718ad0924b6")
        XCTAssertEqual(e.duration, 1218)
        XCTAssertEqual(e.audioLength, 19_499_116)
        XCTAssertEqual(e.audioType, "audio/mpeg")
        XCTAssertTrue(e.audioURL.absoluteString.hasSuffix("&d=1218&size=19499116"), e.audioURL.absoluteString)
        XCTAssertFalse(e.audioURL.absoluteString.contains("&amp;"))
    }

    func testLibsynCDATAGuidAndClockDuration() throws {
        let e = try parse(FixtureFeeds.libsyn).episodes[0]
        XCTAssertEqual(e.guid, "d23f30a4-c7bc-4bf9-9eff-a19b070c8069")
        XCTAssertEqual(e.title, "Atacama Dark Sky Retreat: June 1-7 2027")
        XCTAssertEqual(e.duration, 808)
    }

    func testPRXTranscriptsKeepTheirDeclaredType() throws {
        let feed = try parse(FixtureFeeds.prx)
        XCTAssertEqual(feed.title, "Darknet Diaries")
        XCTAssertEqual(feed.author, "Jack Rhysider")
        let e = feed.episodes[0]
        XCTAssertEqual(e.title, "183: S1REN")
        XCTAssertEqual(e.duration, 3886)
        XCTAssertEqual(e.transcripts.map(\.type), ["text/vtt"])
        XCTAssertEqual(feed.episodes[2].transcripts.map(\.type), ["text/plain"])
    }

    func testBuzzsproutListsEveryTranscriptFormat() throws {
        let e = try parse(FixtureFeeds.buzzsprout).episodes[0]
        XCTAssertEqual(e.transcripts.map(\.type),
                       ["text/html", "application/json", "application/x-subrip", "text/vtt"])
        XCTAssertEqual(e.transcripts.last?.url.absoluteString, "https://www.buzzsprout.com/1/2562823/transcript.vtt")
    }

    // MARK: rules

    private func feed(items: String, channel: String = "<title>Show</title>") -> String {
        """
        <?xml version="1.0"?>
        <rss version="2.0" xmlns:itunes="http://www.itunes.com/dtds/podcast-1.0.dtd"
             xmlns:podcast="https://podcastindex.org/namespace/1.0"><channel>\(channel)\(items)</channel></rss>
        """
    }

    func testItemWithoutEnclosureIsSkipped() throws {
        let f = try parse(feed(items: """
            <item><title>Text post</title><guid>a</guid></item>
            <item><title>Audio</title><guid>b</guid><enclosure url="https://x.test/b.mp3" type="audio/mpeg"/></item>
            """))
        XCTAssertEqual(f.episodes.map(\.guid), ["b"])
    }

    func testNonWebEnclosureIsNotAnEpisode() throws {
        let f = try parse(feed(items: """
            <item><guid>a</guid><enclosure url="ftp://x.test/a.mp3"/></item>
            <item><guid>b</guid><enclosure url="https://x.test/b.mp3"/></item>
            """))
        XCTAssertEqual(f.episodes.map(\.guid), ["b"])
    }

    func testMissingGuidFallsBackToEnclosureURL() throws {
        let f = try parse(feed(items: """
            <item><title>No guid</title><enclosure url="https://x.test/a.mp3"/></item>
            """))
        XCTAssertEqual(f.episodes.first?.guid, "https://x.test/a.mp3")
    }

    func testEmptyGuidFallsBackToEnclosureURL() throws {
        let f = try parse(feed(items: """
            <item><title>Blank</title><guid>  </guid><enclosure url="https://x.test/a.mp3"/></item>
            """))
        XCTAssertEqual(f.episodes.first?.guid, "https://x.test/a.mp3")
    }

    func testEpisodeArtworkPrefersItsOwnImage() throws {
        let f = try parse(feed(items: """
            <item><guid>a</guid><enclosure url="https://x.test/a.mp3"/><itunes:image href="https://x.test/ep.jpg"/></item>
            """, channel: #"<title>S</title><itunes:image href="https://x.test/show.jpg"/>"#))
        XCTAssertEqual(f.artworkURL?.absoluteString, "https://x.test/show.jpg")
        XCTAssertEqual(f.episodes.first?.artworkURL?.absoluteString, "https://x.test/ep.jpg")
    }

    func testChannelFallsBackToRSSImageWhenNoItunesImage() throws {
        let f = try parse(feed(items: "", channel: "<title>S</title><image><url>https://x.test/rss.jpg</url><title>Not me</title></image>"))
        XCTAssertEqual(f.title, "S")
        XCTAssertEqual(f.artworkURL?.absoluteString, "https://x.test/rss.jpg")
    }

    func testItemTitleFallsBackToItunesTitle() throws {
        let f = try parse(feed(items: """
            <item><itunes:title>Only itunes</itunes:title><guid>a</guid><enclosure url="https://x.test/a.mp3"/></item>
            """))
        XCTAssertEqual(f.episodes.first?.title, "Only itunes")
    }

    func testSummaryPrefersDescriptionOverItunesSummary() throws {
        let f = try parse(feed(items: """
            <item><guid>a</guid><enclosure url="https://x.test/a.mp3"/>
            <itunes:summary>short</itunes:summary><description><![CDATA[<p>long</p>]]></description></item>
            <item><guid>b</guid><enclosure url="https://x.test/b.mp3"/><itunes:summary>only</itunes:summary></item>
            """))
        XCTAssertEqual(f.episodes.map(\.summary), ["<p>long</p>", "only"])
    }

    func testTranscriptWithoutURLIsDropped() throws {
        let f = try parse(feed(items: """
            <item><guid>a</guid><enclosure url="https://x.test/a.mp3"/>
            <podcast:transcript type="text/vtt"/><podcast:transcript url="https://x.test/a.srt" type="application/srt" language="en"/></item>
            """))
        XCTAssertEqual(f.episodes.first?.transcripts,
                       [TranscriptLink(url: URL(string: "https://x.test/a.srt")!, type: "application/srt", language: "en")])
    }

    func testNotAFeedIsAnError() {
        XCTAssertThrowsError(try parse("<html><body>nope</body></html>"))
        XCTAssertThrowsError(try parse("<rss><channel><title>unterminated"))
    }

    func testFeedWithoutTitleIsAnError() {
        XCTAssertThrowsError(try parse(feed(items: "", channel: "")))
    }
}
