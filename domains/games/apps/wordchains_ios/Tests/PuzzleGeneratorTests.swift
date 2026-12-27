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
        let date = Date(timeIntervalSince1970: 1_700_000_000)
        let daily = DailyChallenge(date: date, difficulty: .easy, calendar: .current)
        guard let puzzle = PuzzleGenerator(graph: graph, ends: ends).dailyPuzzle(for: daily) else {
            return XCTFail("no puzzle")
        }
        XCTAssertTrue(ends.contains(puzzle.start), puzzle.start)
        XCTAssertTrue(ends.contains(puzzle.target), puzzle.target)
    }

    // With no pair 3–8 words apart, the last tries take any connected pair,
    // still from the saved day's seed: no random draw.
    func testTheDailyFallbackAlsoUsesTheSavedDayAndDifficulty() throws {
        let pair = WordGraph(nodes: ["cat", "cot"], edges: [[1], [0]])
        let generator = PuzzleGenerator(graph: pair)
        var utc = Calendar(identifier: .gregorian)
        utc.timeZone = .gmt
        let daily = DailyChallenge(date: Date(timeIntervalSince1970: 1_796_644_800), difficulty: .easy, calendar: utc)
        let puzzle = try XCTUnwrap(generator.dailyPuzzle(for: daily))
        XCTAssertEqual(puzzle.optimalLength, 2)
        let again = try XCTUnwrap(generator.dailyPuzzle(for: daily))
        XCTAssertEqual([again.start, again.target], [puzzle.start, puzzle.target])
    }

    // A saved day is read back from storage; one that is not a date deals nothing.
    func testTheDailyPuzzleRejectsAMalformedSavedDay() throws {
        let generator = PuzzleGenerator(graph: graph)
        for day in ["", "not-a-day", "2026-13-40", "12/07/2026"] {
            XCTAssertNil(generator.dailyPuzzle(for: try saved(day: day)), day)
        }
        XCTAssertNotNil(generator.dailyPuzzle(for: try saved(day: "2026-12-07")))
    }

    private func saved(day: String) throws -> DailyChallenge {
        let json = try JSONSerialization.data(withJSONObject: ["day": day, "difficulty": Difficulty.easy.rawValue])
        return try JSONDecoder().decode(DailyChallenge.self, from: json)
    }

    // wordchains.uk/play and Android deal the same daily puzzle; game.test.mjs
    // holds these to wordchains_site/test/daily_vectors.tsv. They cover local
    // dates near midnight and a trip from New York to Lisbon.
    func testTheDailyPuzzleMatchesTheWebVersion() throws {
        let generator = PuzzleGenerator(graph: graph)
        let vectors: [(at: TimeInterval, zone: String, day: String, start: String, target: String)] = [
            (1_700_000_000, "UTC", "2023-11-14", "hat", "dog"),
            (1_700_000_000, "Asia/Tokyo", "2023-11-15", "cat", "cog"),
            (1_700_017_200, "America/Los_Angeles", "2023-11-14", "hat", "dog"),
            (1_796_385_600, "Europe/London", "2026-12-04", "cat", "dog"),
            (1_796_385_600, "UTC", "2026-12-04", "cat", "dog"),
            (1_796_558_400, "America/New_York", "2026-12-06", "bat", "cog"),
            (1_796_644_800, "Europe/Lisbon", "2026-12-07", "cog", "dot"),
            (1_796_644_800, "America/New_York", "2026-12-07", "cog", "dot"),
        ]
        for vector in vectors {
            var calendar = Calendar(identifier: .gregorian)
            calendar.timeZone = try XCTUnwrap(TimeZone(identifier: vector.zone))
            let date = Date(timeIntervalSince1970: vector.at)
            let daily = DailyChallenge(date: date, difficulty: .easy, calendar: calendar)
            let puzzle = try XCTUnwrap(generator.dailyPuzzle(for: daily))
            XCTAssertEqual([puzzle.start, puzzle.target], [vector.start, vector.target], vector.zone)
            XCTAssertEqual(daily.storageKey, "\(vector.day).3", vector.zone)
        }
    }
}
