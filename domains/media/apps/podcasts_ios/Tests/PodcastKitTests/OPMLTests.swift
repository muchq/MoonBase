import XCTest
@testable import PodcastKit

final class OPMLTests: XCTestCase {
    func testReadsNestedOutlinesAndDropsDuplicates() throws {
        let opml = """
        <?xml version="1.0" encoding="utf-8"?>
        <opml version="1.0"><head><title>Pocket Casts Feeds</title></head><body>
          <outline text="feeds">
            <outline type="rss" text="Planet Money" xmlUrl="https://feeds.npr.org/510289/podcast.xml" />
            <outline type="rss" text="Darknet &amp; Diaries" title="Darknet Diaries" xmlUrl="https://podcast.darknetdiaries.com" />
            <outline type="rss" text="Again" xmlUrl="https://feeds.npr.org/510289/podcast.xml" />
            <outline text="Folder without a feed" />
          </outline>
        </body></opml>
        """
        let entries = try OPML.parse(Data(opml.utf8))
        XCTAssertEqual(entries, [
            OPMLEntry(feedURL: URL(string: "https://feeds.npr.org/510289/podcast.xml")!, title: "Planet Money"),
            OPMLEntry(feedURL: URL(string: "https://podcast.darknetdiaries.com")!, title: "Darknet Diaries"),
        ])
    }

    func testAnExportReadsBackInOrder() throws {
        let entries = [
            OPMLEntry(feedURL: URL(string: "https://b.test/feed?x=1&y=2")!, title: "Tom & Jerry's \"<Show>\""),
            OPMLEntry(feedURL: URL(string: "http://a.test/f")!, title: "Ça va"),
        ]
        XCTAssertEqual(try OPML.parse(OPML.export(entries)), entries)
    }

    /// OPML requires `text`; an untitled feed is named by its URL.
    func testAnUntitledFeedIsNamedByItsURL() throws {
        let url = URL(string: "https://c.test/f")!
        XCTAssertEqual(try OPML.parse(OPML.export([OPMLEntry(feedURL: url, title: nil)])),
                       [OPMLEntry(feedURL: url, title: url.absoluteString)])
    }

    /// Readers that ignore `title` name the feed by `text`.
    func testAnExportNamesEachFeedInText() throws {
        let opml = String(decoding: OPML.export([OPMLEntry(feedURL: URL(string: "https://a.test/f")!, title: "A & B")]), as: UTF8.self)
        XCTAssertTrue(opml.contains(#"text="A &amp; B""#), opml)
    }

    func testAnExportOfNothingIsStillOPML() throws {
        XCTAssertEqual(try OPML.parse(OPML.export([])), [])
    }

    func testSkipsNonHTTPURLs() throws {
        let opml = #"<opml><body><outline xmlUrl="javascript:alert(1)"/><outline xmlUrl="feed.xml"/><outline xmlUrl="ftp://files.test/f"/><outline xmlUrl="http://ok.test/f"/></body></opml>"#
        XCTAssertEqual(try OPML.parse(Data(opml.utf8)).map(\.feedURL.absoluteString), ["http://ok.test/f"])
    }

    func testMalformedXMLIsAnError() {
        XCTAssertThrowsError(try OPML.parse(Data("<opml><body><outline".utf8)))
    }

    func testNotOPMLIsAnError() {
        XCTAssertThrowsError(try OPML.parse(Data("<rss><channel/></rss>".utf8)))
    }

    /// Lines from a real Pocket Casts export, picked for their quirks: entities,
    /// one title on several URLs, non-ASCII, query strings, `http`, a video feed.
    static let pocketCastsExcerpt = """
    <?xml version="1.0" encoding="utf-8" standalone="no"?>
    <opml version="1.0">
    	<head>
    		<title>Pocket Casts Feeds</title>
    	</head>
    	<body>
    		<outline text="feeds">
    			<outline text="Kubernetes Podcast from Google" xmlUrl="https://rss.libsyn.com/shows/419861/destinations/3486674.xml" type="rss" />
    			<outline type="rss" text="Software Engineering Daily" xmlUrl="https://softwareengineeringdaily.com/feed/podcast/" />
    			<outline text="Software Engineering Daily" xmlUrl="https://softwareengineeringdaily.com/category/cloud-engineering/feed/" type="rss" />
    			<outline text="Confluent Developer ft. Tim Berglund, Adi Polak &amp; Viktor Gamov" xmlUrl="https://rss.buzzsprout.com/186154.rss" type="rss" />
    			<outline type="rss" xmlUrl="https://feeds.simplecast.com/wWga3YME" text="Geek&apos;s Guide to the Galaxy - A Science Fiction Podcast" />
    			<outline text="The Numberphile Podcast" xmlUrl="https://www.numberphile.com/podcast?format=rss" type="rss" />
    			<outline type="rss" xmlUrl="https://feeds.soundcloud.com/users/soundcloud:users:215740450/sounds.rss" text="The InfoQ Podcast" />
    			<outline xmlUrl="https://feeds.simplecast.com/dHoohVNH" text="Conan O’Brien Needs A Friend" type="rss" />
    			<outline xmlUrl="https://tlbh.it/feed.xml" text="TLB Hit 💥" type="rss" />
    			<outline xmlUrl="https://podcasts.ox.ac.uk/feeds/ec56aa75-6949-4359-8b58-34f477314993/video.xml" text="The Secrets of Mathematics" type="rss" />
    			<outline text="Japanese podcast for beginners (Nihongo con Teppei)" type="rss" xmlUrl="http://nihongoconteppei.com/feed/podcast" />
    		</outline>
    	</body>
    </opml>
    """

    func testPocketCastsExcerpt() throws {
        let entries = try OPML.parse(Data(Self.pocketCastsExcerpt.utf8))
        XCTAssertEqual(entries.map(\.title), [
            "Kubernetes Podcast from Google",
            "Software Engineering Daily",
            "Software Engineering Daily",
            "Confluent Developer ft. Tim Berglund, Adi Polak & Viktor Gamov",
            "Geek's Guide to the Galaxy - A Science Fiction Podcast",
            "The Numberphile Podcast",
            "The InfoQ Podcast",
            "Conan O’Brien Needs A Friend",
            "TLB Hit 💥",
            "The Secrets of Mathematics",
            "Japanese podcast for beginners (Nihongo con Teppei)",
        ])
        XCTAssertEqual(entries[5].feedURL.absoluteString, "https://www.numberphile.com/podcast?format=rss")
        XCTAssertEqual(entries[6].feedURL.absoluteString, "https://feeds.soundcloud.com/users/soundcloud:users:215740450/sounds.rss")
        XCTAssertEqual(entries[10].feedURL.scheme, "http")
    }

    /// A full export stays off the public repo. Point PODCASTS_LOCAL_OPML at one
    /// to check that every subscription in it imports.
    func testLocalExportImportsEveryOutline() throws {
        guard let path = ProcessInfo.processInfo.environment["PODCASTS_LOCAL_OPML"] else {
            throw XCTSkip("PODCASTS_LOCAL_OPML not set")
        }
        let data = try Data(contentsOf: URL(fileURLWithPath: path))
        let text = String(decoding: data, as: UTF8.self)
        let declared = Set(text.components(separatedBy: "xmlUrl=\"").dropFirst().map { $0.prefix { $0 != "\"" } })
        XCTAssertEqual(try OPML.parse(data).count, declared.count)
    }
}
