import XCTest
@testable import PodcastKit

/// Manual order. Podcasts share one order; each folder, and the unfiled
/// list, shows its members in it.
final class OrderTests: XCTestCase {
    private var library: Library!

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
    }

    @discardableResult
    private func podcast(_ name: String) throws -> Int64 {
        try library.addPodcast(feedURL: URL(string: "https://x.test/\(name)")!, title: name)
    }

    private func titles(in folder: Int64?) throws -> [String] {
        try library.podcasts().filter { $0.folderID == folder }.map(\.title)
    }

    func testFoldersCanBeReordered() throws {
        let a = try library.createFolder(named: "A")
        let b = try library.createFolder(named: "B")
        let c = try library.createFolder(named: "C")
        try library.reorderFolders([c, a, b])
        XCTAssertEqual(try library.folders().map(\.name), ["C", "A", "B"])
        try library.createFolder(named: "D")
        XCTAssertEqual(try library.folders().map(\.name), ["C", "A", "B", "D"], "new folders go last")
        try library.reorderFolders([a, b, c])
        XCTAssertEqual(try library.folders().map(\.name), ["A", "B", "C", "D"], "reordering again starts from the current order")
    }

    func testReorderingOneListLeavesTheOthers() throws {
        let news = try library.createFolder(named: "News")
        let a = try podcast("a"), n1 = try podcast("n1"), b = try podcast("b"), n2 = try podcast("n2")
        let c = try podcast("c")
        try library.move(podcastIDs: [n1, n2], to: news)
        try library.reorderPodcasts([c, a, b])
        XCTAssertEqual(try titles(in: nil), ["c", "a", "b"])
        XCTAssertEqual(try titles(in: news), ["n1", "n2"])
        try library.reorderPodcasts([n2, n1])
        XCTAssertEqual(try titles(in: news), ["n2", "n1"])
        XCTAssertEqual(try titles(in: nil), ["c", "a", "b"])
    }

    func testFilingPutsPodcastsLastInTheirNewListInTheirOldOrder() throws {
        let news = try library.createFolder(named: "News")
        let a = try podcast("a"), b = try podcast("b"), c = try podcast("c"), d = try podcast("d")
        try library.move(podcastID: a, to: news)
        try library.move(podcastIDs: [d, b], to: news)
        XCTAssertEqual(try titles(in: news), ["a", "b", "d"], "a batch keeps the order it had")
        try library.reorderPodcasts([d, b])
        let tech = try library.createFolder(named: "Tech")
        try library.move(podcastIDs: [b, d], to: tech)
        XCTAssertEqual(try titles(in: tech), ["d", "b"], "the order shown, not the order passed or added")
        try library.reorderPodcasts([c])
        try library.move(podcastID: a, to: nil)
        XCTAssertEqual(try titles(in: nil), ["c", "a"], "unfiling also goes last")
    }

    /// A list drawn before an unsubscribe can name a podcast that is gone.
    func testReorderingWithAStaleOrRepeatedIDStillWorks() throws {
        let a = try podcast("a"), b = try podcast("b"), gone = try podcast("gone")
        try library.remove(podcastID: gone)
        try library.reorderPodcasts([b, gone, b, a])
        XCTAssertEqual(try titles(in: nil), ["b", "a"])
        try library.reorderPodcasts([a, b])
        XCTAssertEqual(try titles(in: nil), ["a", "b"], "positions stay distinct")
    }

    func testNewSubscriptionsGoLast() throws {
        let a = try podcast("a"), b = try podcast("b")
        try library.reorderPodcasts([b, a])
        try podcast("c")
        XCTAssertEqual(try titles(in: nil), ["b", "a", "c"])
    }

    func testUpgradingKeepsTheOrderThingsWereAddedIn() throws {
        let path = NSTemporaryDirectory() + "order-\(UUID().uuidString).sqlite"
        defer { try? FileManager.default.removeItem(atPath: path) }
        let old = try Database(path: path)
        try old.migrate(Array(Library.migrations.prefix(3)))
        try old.run("INSERT INTO podcast(id, feed_url, title) VALUES (1, 'https://x.test/z', 'Z'), (2, 'https://x.test/a', 'A')")
        try old.run("INSERT INTO folder(id, name, key) VALUES (1, 'Zed', 'zed'), (2, 'Ay', 'ay')")
        let upgraded = try Library(database: Database(path: path))
        XCTAssertEqual(try upgraded.podcasts().map(\.title), ["Z", "A"])
        XCTAssertEqual(try upgraded.folders().map(\.name), ["Zed", "Ay"])
        try upgraded.addPodcast(feedURL: URL(string: "https://x.test/m")!, title: "M")
        XCTAssertEqual(try upgraded.podcasts().map(\.title), ["Z", "A", "M"])
        try upgraded.reorderPodcasts([2, 1])
        try upgraded.reorderFolders([2, 1])
        XCTAssertEqual(try upgraded.podcasts().map(\.title), ["A", "Z", "M"], "upgraded rows can be reordered")
        XCTAssertEqual(try upgraded.folders().map(\.name), ["Ay", "Zed"])
    }
}

final class AlphabeticalTests: XCTestCase {
    private var library: Library!

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
    }

    @discardableResult
    private func podcast(_ name: String) throws -> Int64 {
        try library.addPodcast(feedURL: URL(string: "https://x.test/\(name.hashValue)")!, title: name)
    }

    private func titles(in folder: Int64?) throws -> [String] {
        try library.podcasts().filter { $0.folderID == folder }.map(\.title)
    }

    func testSortingAListAlphabeticallyLeavesTheOthers() throws {
        let news = try library.createFolder(named: "News")
        try podcast("Zeitgeist"); try podcast("Ärzte"); try podcast("Show 10"); try podcast("show 9")
        let n2 = try podcast("n2"), n1 = try podcast("n1")
        try library.move(podcastIDs: [n2, n1], to: news)
        try library.sortPodcastsAlphabetically(in: nil)
        XCTAssertEqual(try titles(in: nil), ["Ärzte", "show 9", "Show 10", "Zeitgeist"])
        XCTAssertEqual(try titles(in: news), ["n2", "n1"])
        try library.sortPodcastsAlphabetically(in: news)
        XCTAssertEqual(try titles(in: news), ["n1", "n2"])
    }

    func testSortingFoldersAlphabetically() throws {
        try library.createFolder(named: "Folder 10")
        try library.createFolder(named: "Zeitgeist")
        try library.createFolder(named: "Ärzte")
        try library.createFolder(named: "folder 9")
        try library.sortFoldersAlphabetically()
        XCTAssertEqual(try library.folders().map(\.name), ["Ärzte", "folder 9", "Folder 10", "Zeitgeist"])
    }

    func testAlphabeticalOrderForPickers() {
        let names = ["b", "Äpfel", "a 10", "A 9"]
        XCTAssertEqual(names.sorted(by: Library.alphabetical), ["A 9", "a 10", "Äpfel", "b"])
    }

    func testDeletingAFolderPutsItsPodcastsLastInTheirOrder() throws {
        let news = try library.createFolder(named: "News")
        try podcast("a")
        let n1 = try podcast("n1"), n2 = try podcast("n2")
        try library.move(podcastIDs: [n2], to: news)
        try library.move(podcastIDs: [n1], to: news)
        try podcast("d")
        try library.deleteFolder(news)
        XCTAssertEqual(try titles(in: nil), ["a", "d", "n2", "n1"])
    }
}
