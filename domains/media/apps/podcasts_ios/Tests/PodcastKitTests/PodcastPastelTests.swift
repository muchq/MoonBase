import XCTest
@testable import PodcastKit

final class PodcastPastelTests: XCTestCase {
    func testUpgradingLeavesShowsPlainAndTheSwitchStaysWithOneSubscription() throws {
        let path = NSTemporaryDirectory() + "pastels-\(UUID().uuidString).sqlite"
        defer { try? FileManager.default.removeItem(atPath: path) }
        let db = try Database(path: path)
        try db.migrate(Array(Library.migrations.dropLast()))
        try db.run("INSERT INTO podcast(id, feed_url, title) VALUES (1, 'https://x.test/a', 'A')")
        let library = try Library(database: db)
        XCTAssertEqual(try library.podcast(id: 1)?.randomPastel, false)
        let second = try library.addPodcast(feedURL: URL(string: "https://x.test/b")!, title: "B")
        try library.setRandomPastel(true, podcastID: 1)
        let reopened = try Library(database: Database(path: path))
        XCTAssertEqual(try reopened.podcast(id: 1)?.randomPastel, true)
        XCTAssertEqual(try reopened.podcast(id: second)?.randomPastel, false)
        try reopened.setRandomPastel(false, podcastID: 1)
        XCTAssertEqual(try library.podcast(id: 1)?.randomPastel, false)
    }

    func testEachShowAvoidsItsPreviousGradientEvenAfterAnotherShowOpens() {
        var pastels = PodcastPastels()
        var previous: [Int64: Int] = [:]
        for _ in 0..<50 {
            for id in Int64(1)...3 {
                let number = pastels.draw(for: id)
                XCTAssertTrue((1...8).contains(number))
                XCTAssertNotEqual(previous[id], number)
                previous[id] = number
            }
        }
    }
}
