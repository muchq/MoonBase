import XCTest
@testable import PodcastKit

final class FolderTests: XCTestCase {
    private var library: Library!

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
    }

    private func podcast(_ name: String) throws -> Int64 {
        try library.addPodcast(feedURL: URL(string: "https://x.test/\(name)")!, title: name)
    }

    func testSubscriptionsMoveToANewPhone() throws {
        let news = try library.createFolder(named: "News")
        try library.createFolder(named: "Empty")
        let (a, b, _) = (try podcast("a"), try podcast("b"), try podcast("c"))
        try library.move(podcastIDs: [a, b], to: news)
        try library.reorderPodcasts([b, a])
        let subscriptions = try library.subscriptions()
        XCTAssertEqual(subscriptions.folders, ["News", "Empty"])
        XCTAssertEqual(subscriptions.feeds.map(\.title), ["b", "a", "c"])
        XCTAssertEqual(subscriptions.feeds.map(\.folder), ["News", "News", nil])

        let other = try Library(database: Database(path: ":memory:"))
        try other.add(OPML.parse(library.exportOPML()))
        XCTAssertEqual(try other.subscriptions(), subscriptions)
    }

    /// An import adds, and never rearranges.
    func testAddingSubscriptionsLeavesFiledPodcastsWhereTheyAre() throws {
        let news = try library.createFolder(named: "News"), mine = try library.createFolder(named: "Mine")
        try library.move(podcastID: podcast("filed"), to: mine)
        _ = try podcast("unfiled")
        try library.add(Subscriptions(folders: ["news", "New"], feeds: ["filed", "unfiled", "added"].map { (name: String) in
            OPMLEntry(feedURL: URL(string: "https://x.test/\(name)")!, title: name, folder: "news")
        }))
        XCTAssertEqual(try library.folders().map(\.name), ["News", "Mine", "New"], "an existing name is reused")
        let filed = Dictionary(uniqueKeysWithValues: try library.podcasts().map { ($0.title, $0.folderID) })
        XCTAssertEqual(filed, ["filed": mine, "unfiled": news, "added": news])
    }

    func testAnImportThatFailsPartWayAddsNothing() throws {
        let feed = OPMLEntry(feedURL: URL(string: "https://x.test/a")!, title: "a")
        XCTAssertThrowsError(try library.add(Subscriptions(folders: ["News", " "], feeds: [feed])))
        XCTAssertEqual(try library.subscriptions(), Subscriptions(feeds: []))
    }

    func testFoldersKeepTheOrderTheyWereMadeIn() throws {
        try library.createFolder(named: "News")
        try library.createFolder(named: "comedy")
        XCTAssertEqual(try library.folders().map(\.name), ["News", "comedy"])
    }

    func testFolderNamesAreTrimmedAndRequired() throws {
        let id = try library.createFolder(named: "  Tech \n")
        XCTAssertEqual(try library.folders().first { $0.id == id }?.name, "Tech")
        XCTAssertThrowsError(try library.createFolder(named: "   ")) {
            XCTAssertEqual($0 as? FolderError, .emptyName)
        }
    }

    func testFolderNamesAreUniqueIgnoringCase() throws {
        try library.createFolder(named: "News")
        XCTAssertThrowsError(try library.createFolder(named: "news")) {
            XCTAssertEqual($0 as? FolderError, .nameTaken)
        }
        let other = try library.createFolder(named: "Tech")
        XCTAssertThrowsError(try library.renameFolder(other, to: "NEWS")) {
            XCTAssertEqual($0 as? FolderError, .nameTaken)
        }
        try library.renameFolder(other, to: "tech")
        XCTAssertEqual(try library.folders().map(\.name), ["News", "tech"], "a folder may change its own case")
    }

    /// The name alert disables Save rather than failing after it closes.
    func testATakenNameIsKnownBeforeSaving() throws {
        let news = try library.createFolder(named: "News")
        XCTAssertTrue(try library.isFolderNameTaken(" news "))
        XCTAssertTrue(try library.isFolderNameTaken("NEWS", except: 999))
        XCTAssertFalse(try library.isFolderNameTaken("NEWS", except: news), "renaming to its own name in another case")
        XCTAssertFalse(try library.isFolderNameTaken("Tech"))
        XCTAssertFalse(try library.isFolderNameTaken("   "))
    }

    func testNonASCIINamesAreUniqueIgnoringCase() throws {
        try library.createFolder(named: "Ünterhaltung")
        XCTAssertThrowsError(try library.createFolder(named: "ünterhaltung")) {
            XCTAssertEqual($0 as? FolderError, .nameTaken)
        }
    }

    func testComposedAndDecomposedNamesAreOneName() throws {
        try library.createFolder(named: "Caf\u{E9}")
        XCTAssertThrowsError(try library.createFolder(named: "Cafe\u{301}")) {
            XCTAssertEqual($0 as? FolderError, .nameTaken)
        }
    }

    func testMovingSeveralPodcastsFilesThemAll() throws {
        let news = try library.createFolder(named: "News")
        let a = try podcast("a"), b = try podcast("b"), c = try podcast("c")
        try library.move(podcastIDs: [a, b], to: news)
        XCTAssertEqual(try [a, b, c].map { try library.podcast(id: $0)?.folderID }, [news, news, nil])
        try library.move(podcastIDs: [a, b], to: nil)
        XCTAssertEqual(try [a, b].map { try library.podcast(id: $0)?.folderID }, [nil, nil])
    }

    func testAPodcastIsInAtMostOneFolder() throws {
        let news = try library.createFolder(named: "News")
        let tech = try library.createFolder(named: "Tech")
        let p = try podcast("p"), bystander = try podcast("b")
        XCTAssertNil(try library.podcast(id: p)?.folderID, "new podcasts are unfiled")
        try library.move(podcastID: p, to: news)
        XCTAssertEqual(try library.podcast(id: p)?.folderID, news)
        XCTAssertNil(try library.podcast(id: bystander)?.folderID)
        try library.move(podcastID: p, to: tech)
        XCTAssertEqual(try library.podcast(id: p)?.folderID, tech)
        try library.move(podcastID: p, to: nil)
        XCTAssertNil(try library.podcast(id: p)?.folderID)
    }

    func testDeletingAFolderUnfilesItsPodcasts() throws {
        let news = try library.createFolder(named: "News")
        let tech = try library.createFolder(named: "Tech")
        let p = try podcast("p"), kept = try podcast("k")
        try library.move(podcastID: p, to: news)
        try library.move(podcastID: kept, to: tech)
        try library.deleteFolder(news)
        XCTAssertEqual(try library.folders().map(\.id), [tech])
        XCTAssertEqual(try library.podcast(id: kept)?.folderID, tech)
        XCTAssertNotNil(try library.podcast(id: p), "the podcast stays subscribed")
        XCTAssertNil(try library.podcast(id: p)?.folderID)
    }

    func testOtherDatabaseErrorsAreNotReportedAsATakenName() throws {
        let path = NSTemporaryDirectory() + "folders-\(UUID().uuidString).sqlite"
        defer { try? FileManager.default.removeItem(atPath: path) }
        let library = try Library(database: Database(path: path))
        try Database(path: path).execute("DROP TABLE folder")
        XCTAssertThrowsError(try library.createFolder(named: "News")) {
            XCTAssertNil($0 as? FolderError)
        }
    }

    func testMovingIntoAMissingFolderFails() throws {
        let p = try podcast("p")
        XCTAssertThrowsError(try library.move(podcastID: p, to: 999))
        XCTAssertNil(try library.podcast(id: p)?.folderID)
    }

    func testUpgradingAVersionTwoLibraryLeavesEverythingUnfiled() throws {
        let path = NSTemporaryDirectory() + "folders-\(UUID().uuidString).sqlite"
        defer { try? FileManager.default.removeItem(atPath: path) }
        let old = try Database(path: path)
        try old.migrate(Array(Library.migrations.prefix(2)))
        try old.run("INSERT INTO podcast(id, feed_url, title) VALUES (1, 'https://x.test/f', 'S')")
        let upgraded = try Library(database: Database(path: path))
        XCTAssertNil(try upgraded.podcast(id: 1)?.folderID)
        XCTAssertEqual(try upgraded.folders(), [])
    }
}

final class ShelfTests: XCTestCase {
    private func podcast(_ id: Int64, _ title: String, in folder: Int64? = nil) -> Podcast {
        Podcast(id: id, feedURL: URL(string: "https://x.test/\(id)")!, title: title, author: nil, summary: nil,
                artworkURL: nil, validators: Validators(), lastRefreshedAt: nil, autoDownload: false, folderID: folder)
    }

    func testFoldersComeFirstThenUnfiledPodcasts() {
        let folders = [Folder(id: 1, name: "News"), Folder(id: 2, name: "Tech")]
        let podcasts = [podcast(10, "A"), podcast(11, "B", in: 2), podcast(12, "C", in: 1), podcast(13, "D", in: 1),
                        podcast(14, "E")]
        let shelf = Shelf(folders: folders, podcasts: podcasts)
        XCTAssertEqual(shelf.folders.map(\.folder.name), ["News", "Tech"])
        XCTAssertEqual(shelf.folders.map { $0.podcasts.map(\.title) }, [["C", "D"], ["B"]])
        XCTAssertEqual(shelf.unfiled.map(\.title), ["A", "E"])
    }

    func testEmptyFoldersAreKept() {
        let shelf = Shelf(folders: [Folder(id: 1, name: "New")], podcasts: [podcast(10, "A")])
        XCTAssertEqual(shelf.folders.map(\.podcasts.count), [0], "a folder just made is shown so it can be filled")
    }

    func testAPodcastInAFolderThatIsGoneIsUnfiled() {
        let shelf = Shelf(folders: [], podcasts: [podcast(10, "A", in: 7)])
        XCTAssertEqual(shelf.unfiled.map(\.title), ["A"], "never hidden")
    }
}
