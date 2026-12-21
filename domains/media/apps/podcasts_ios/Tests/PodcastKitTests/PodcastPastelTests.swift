import XCTest
@testable import PodcastKit

final class PodcastPastelTests: XCTestCase {
    func testUpgradingKeepsExistingOptInsAndOtherShowsFollowDefault() throws {
        let path = NSTemporaryDirectory() + "pastels-\(UUID().uuidString).sqlite"
        defer { try? FileManager.default.removeItem(atPath: path) }
        let db = try Database(path: path)
        try db.migrate(Array(Library.migrations.dropLast()))
        try db.run("INSERT INTO podcast(id, feed_url, title) VALUES (1, 'https://x.test/a', 'A')")
        let library = try Library(database: db)
        XCTAssertFalse(try library.randomPastelDefault())
        XCTAssertEqual(try library.podcast(id: 1)?.randomPastel, .followDefault)
        // Simulate a 0.1.46 opt-in independently of the new writer.
        try db.run("UPDATE podcast SET random_pastel = 1 WHERE id = 1")
        let second = try library.addPodcast(feedURL: URL(string: "https://x.test/b")!, title: "B")
        let reopened = try Library(database: Database(path: path))
        XCTAssertEqual(try reopened.podcast(id: 1)?.randomPastel, .always)
        XCTAssertEqual(try reopened.podcast(id: second)?.randomPastel, .followDefault)
    }

    func testDefaultAppliesToExistingAndNewShowsAndOverridesSurviveReopen() throws {
        let db = try Database(path: ":memory:")
        let library = try Library(database: db)
        let a = try library.addPodcast(feedURL: URL(string: "https://x.test/a")!, title: "A")
        try library.setRandomPastelDefault(true)
        let b = try library.addPodcast(feedURL: URL(string: "https://x.test/b")!, title: "B")
        func enabled() throws -> [Bool] {
            let reopened = try Library(database: db)
            let on = try reopened.randomPastelDefault()
            return try reopened.podcasts().map { $0.randomPastel.isEnabled(defaultOn: on) }
        }
        XCTAssertEqual(try enabled(), [true, true])
        try library.setRandomPastel(.never, podcastID: a)
        try library.setRandomPastel(.always, podcastID: b)
        XCTAssertEqual(try enabled(), [false, true])
        try library.setRandomPastelDefault(false)
        XCTAssertFalse(try library.randomPastelDefault())
        XCTAssertEqual(try enabled(), [false, true])
        try library.setRandomPastel(.followDefault, podcastID: b)
        XCTAssertEqual(try enabled(), [false, false])
        try library.setRandomPastelDefault(true)
        XCTAssertEqual(try enabled(), [false, true])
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
