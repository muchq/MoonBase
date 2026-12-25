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
          </outline>
        </body></opml>
        """
        let entries = try OPML.parse(Data(opml.utf8)).feeds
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
        XCTAssertEqual(try OPML.parse(OPML.export(Subscriptions(feeds: entries))).feeds, entries)
    }

    /// OPML requires `text`; an untitled feed is named by its URL.
    func testAnUntitledFeedIsNamedByItsURL() throws {
        let url = URL(string: "https://c.test/f")!
        XCTAssertEqual(try OPML.parse(OPML.export(Subscriptions(feeds: [OPMLEntry(feedURL: url, title: nil)]))).feeds,
                       [OPMLEntry(feedURL: url, title: url.absoluteString)])
    }

    /// Readers that ignore `title` name the feed by `text`.
    func testAnExportNamesEachFeedInText() throws {
        let opml = String(decoding: OPML.export(Subscriptions(feeds: [OPMLEntry(feedURL: URL(string: "https://a.test/f")!, title: "A & B")])), as: UTF8.self)
        XCTAssertTrue(opml.contains(#"text="A &amp; B""#), opml)
    }

    func testAnExportOfNothingIsStillOPML() throws {
        XCTAssertEqual(try OPML.parse(OPML.export(Subscriptions(feeds: []))), Subscriptions(feeds: []))
    }

    func testFoldersReadBackInOrderEvenEmpty() throws {
        let subscriptions = Subscriptions(folders: ["News & \"Views\"", "Empty", "Science"], feeds: [
            feed("b", in: "News & \"Views\""), feed("a", in: "News & \"Views\""), feed("c", in: "Science"), feed("d"),
        ])
        XCTAssertEqual(try OPML.parse(OPML.export(subscriptions)), subscriptions)
    }

    /// With nothing else in the file, a folder looks like another app's wrapper.
    func testALoneFolderIsKept() throws {
        let subscriptions = Subscriptions(folders: ["News"], feeds: [feed("a", in: "News")])
        XCTAssertEqual(try OPML.parse(OPML.export(subscriptions)), subscriptions)
    }

    /// Other apps see a folder as an outline around its feeds.
    func testAnExportNestsFeedsInTheirFolder() throws {
        let body = try XMLElement.parse(OPML.export(Subscriptions(folders: ["News"], feeds: [feed("a", in: "News"), feed("b")]))).child("body")
        let outlines = body?.all("outline") ?? []
        XCTAssertEqual(outlines.map { $0.attributes["text"] }, ["News", "b"])
        XCTAssertNil(outlines.first?.attributes["xmlUrl"])
        XCTAssertEqual(outlines.first?.all("outline").map { $0.attributes["text"] }, ["a"])
    }

    func testFoldersInsideAWrapperAreFolders() throws {
        XCTAssertEqual(try parse("""
        <outline text="feeds"><outline text="News"><outline text="a" xmlUrl="https://a.test/f"/></outline>
        <outline text="b" xmlUrl="https://b.test/f"/></outline>
        """), Subscriptions(folders: ["News"], feeds: [feed("a", in: "News"), feed("b")]))
    }

    /// Folders here are one deep: the closest name wins, and one that holds
    /// only other folders isn't kept.
    func testDeeperNestingFilesUnderTheClosestName() throws {
        XCTAssertEqual(try parse("""
        <outline text="Everything"><outline text="Tech">
          <outline text="a" xmlUrl="https://a.test/f"/>
          <outline text="Swift"><outline text="b" xmlUrl="https://b.test/f"/></outline>
          <outline text=" "><outline text="c" xmlUrl="https://c.test/f"/></outline>
        </outline></outline>
        """), Subscriptions(folders: ["Tech", "Swift"], feeds: [feed("a", in: "Tech"), feed("b", in: "Swift"), feed("c", in: "Tech")]))
    }

    /// The first folder has it; the second is still a folder.
    func testAFeedInTwoFoldersIsFiledOnce() throws {
        XCTAssertEqual(try parse("""
        <outline text="One"><outline text="a" xmlUrl="https://a.test/f"/></outline>
        <outline text="Two"><outline text="a" xmlUrl="https://a.test/f"/></outline>
        """), Subscriptions(folders: ["One", "Two"], feeds: [feed("a", in: "One")]))
    }

    /// Links, playlists and feeds that can't be read aren't empty folders.
    func testOtherOutlinesAreNotFolders() throws {
        XCTAssertEqual(try parse("""
        <outline text="Site" type="link" url="https://a.test"/>
        <outline text="playlists"><outline text="All" type="podcast-playlist"/></outline>
        <outline text="Bad" xmlUrl="ftp://a.test/f"/>
        <outline/>
        """), Subscriptions(feeds: []))
    }

    private func parse(_ body: String) throws -> Subscriptions {
        try OPML.parse(Data("<opml><body>\(body)</body></opml>".utf8))
    }

    private func feed(_ name: String, in folder: String? = nil) -> OPMLEntry {
        OPMLEntry(feedURL: URL(string: "https://\(name).test/f")!, title: name, folder: folder)
    }

    func testSkipsNonHTTPURLs() throws {
        let opml = #"<opml><body><outline xmlUrl="javascript:alert(1)"/><outline xmlUrl="feed.xml"/><outline xmlUrl="ftp://files.test/f"/><outline xmlUrl="http://ok.test/f"/></body></opml>"#
        XCTAssertEqual(try OPML.parse(Data(opml.utf8)).feeds.map(\.feedURL.absoluteString), ["http://ok.test/f"])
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
        let parsed = try OPML.parse(Data(Self.pocketCastsExcerpt.utf8))
        XCTAssertEqual(parsed.folders, [], "its wrapper isn't a folder")
        let entries = parsed.feeds
        XCTAssertEqual(entries.compactMap(\.folder), [])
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
        XCTAssertEqual(try OPML.parse(data).feeds.count, declared.count)
    }
}
