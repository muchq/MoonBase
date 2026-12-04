import XCTest
@testable import WordChains

// The generator draws every puzzle's ends from the puzzle words, random and
// daily alike (#1738).
final class PuzzleGeneratorTests: XCTestCase {

    // A ring of 3-letter words, every pair joined within a few steps.
    private let graph = WordGraph(
        nodes: ["bat", "cat", "cot", "cog", "dog", "dot", "hot", "hat"],
        edges: [[1, 7], [0, 2], [1, 3, 5, 6], [2, 4], [3, 5], [2, 4, 6], [2, 5, 7], [0, 6]]
    )

    func testRandomPuzzlesStartAndEndOnPuzzleWords() {
        let ends: Set<String> = ["cat", "dog", "hat"]
        let generator = PuzzleGenerator(graph: graph, ends: ends)
        for _ in 0..<50 {
            guard let puzzle = generator.randomPuzzle(difficulty: .easy) else { return XCTFail("no puzzle") }
            XCTAssertTrue(ends.contains(puzzle.start), puzzle.start)
            XCTAssertTrue(ends.contains(puzzle.target), puzzle.target)
        }
    }

    // The app builds its generator this way: with the bundle's puzzle words,
    // never without them while the bundle has them.
    func testTheAppsGeneratorTakesTheBundlesPuzzleWords() throws {
        let dir = FileManager.default.temporaryDirectory.appendingPathComponent("generator-words-\(UUID())")
        try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: dir) }
        try "cat\ndog\n".write(to: dir.appendingPathComponent(PuzzleWords.fileName), atomically: true, encoding: .utf8)
        let generator = PuzzleGenerator.bundled(graph: graph, in: try XCTUnwrap(Bundle(url: dir)))
        XCTAssertEqual(generator.ends, ["cat", "dog"])
    }

    func testTheDailyPuzzleStartsAndEndsOnPuzzleWords() {
        let ends: Set<String> = ["cat", "dog", "hat"]
        guard let puzzle = PuzzleGenerator(graph: graph, ends: ends).dailyPuzzle(difficulty: .easy) else {
            return XCTFail("no puzzle")
        }
        XCTAssertTrue(ends.contains(puzzle.start), puzzle.start)
        XCTAssertTrue(ends.contains(puzzle.target), puzzle.target)
    }

    // wordchains.uk/play deals the same daily puzzle; these vectors are
    // DAILY_VECTORS in wordchains_site/test/game.test.mjs. Tokyo and London
    // are where a naive local-day count would differ.
    func testTheDailyPuzzleMatchesTheWebVersion() throws {
        let generator = PuzzleGenerator(graph: graph)
        let vectors: [(at: TimeInterval, zone: String, day: String, start: String, target: String)] = [
            (1_700_000_000, "UTC", "2023-11-14", "hat", "dog"),
            (1_700_000_000, "Asia/Tokyo", "2023-11-15", "hat", "dog"),
            (1_700_017_200, "America/Los_Angeles", "2023-11-14", "hat", "dog"),
            (1_796_385_600, "Europe/London", "2026-12-04", "bat", "cog"),
            (1_796_385_600, "UTC", "2026-12-04", "cat", "dog"),
        ]
        for vector in vectors {
            var calendar = Calendar(identifier: .gregorian)
            calendar.timeZone = try XCTUnwrap(TimeZone(identifier: vector.zone))
            let date = Date(timeIntervalSince1970: vector.at)
            let puzzle = try XCTUnwrap(generator.dailyPuzzle(difficulty: .easy, date: date, calendar: calendar))
            XCTAssertEqual([puzzle.start, puzzle.target], [vector.start, vector.target], vector.zone)
            XCTAssertEqual(DailyChallenge(date: date, difficulty: .easy, calendar: calendar).day, vector.day, vector.zone)
        }
    }
}
