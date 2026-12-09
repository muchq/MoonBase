import Foundation

/// Generates puzzles by picking word pairs with known shortest paths from the word graph.
struct PuzzleGenerator {
    let graph: WordGraph
    /// The words a puzzle may start and end on (PuzzleWords); nil, any graph word.
    let ends: Set<String>?
    private let candidatesByDifficulty: [Difficulty: [String]]

    init(graph: WordGraph, ends: Set<String>? = nil) {
        self.graph = graph
        self.ends = ends
        self.candidatesByDifficulty = Dictionary(uniqueKeysWithValues: Difficulty.allCases.map { difficulty in
            (difficulty, graph.puzzleEnds(ofLength: difficulty.letterCount, among: ends))
        })
    }

    /// The app's generator: the graph, with the bundle's puzzle words.
    static func bundled(graph: WordGraph, in bundle: Bundle = .main) -> PuzzleGenerator {
        PuzzleGenerator(graph: graph, ends: PuzzleWords.load(from: bundle))
    }

    /// Random puzzle for the given difficulty.
    func randomPuzzle(difficulty: Difficulty) -> Puzzle? {
        guard let candidates = candidatesByDifficulty[difficulty], candidates.count >= 2 else { return nil }

        // Try to find a pair with a path of reasonable length (3-8 words)
        for _ in 0..<100 {
            let start = candidates.randomElement()!
            let target = candidates.randomElement()!
            if start == target { continue }

            if let path = graph.shortestPath(from: start, to: target) {
                let len = path.count
                if len >= 3 && len <= 8 {
                    return Puzzle(
                        start: start,
                        target: target,
                        optimalLength: len,
                        difficulty: difficulty
                    )
                }
            }
        }

        // Fallback: accept any connected pair
        for _ in 0..<50 {
            let start = candidates.randomElement()!
            let target = candidates.randomElement()!
            if start == target { continue }
            if let path = graph.shortestPath(from: start, to: target) {
                return Puzzle(
                    start: start,
                    target: target,
                    optimalLength: path.count,
                    difficulty: difficulty
                )
            }
        }

        return nil
    }

    /// Use the same local date and difficulty that identify the saved result.
    func dailyPuzzle(for challenge: DailyChallenge) -> Puzzle? {
        let difficulty = challenge.difficulty
        guard let candidates = candidatesByDifficulty[difficulty], candidates.count >= 2 else { return nil }

        // Read the date at UTC midnight so the device's time zone cannot shift the seed.
        let format = Date.ISO8601FormatStyle(timeZone: .gmt).year().month().day()
        guard let day = try? format.parse(challenge.day) else { return nil }
        let daysSinceEpoch = Int(day.timeIntervalSince1970 / 86_400)

        // Use day as seed for deterministic selection
        var seed = UInt64(bitPattern: Int64(daysSinceEpoch &* 2654435761 &+ difficulty.rawValue &* 7919))

        // Keep the fallback seeded too. Only the last 50 tries accept any connected pair.
        for attempt in 0..<250 {
            seed = seed &* 6364136223846793005 &+ 1442695040888963407 // LCG
            let startIdx = Int(seed >> 33) % candidates.count
            seed = seed &* 6364136223846793005 &+ 1442695040888963407
            let targetIdx = Int(seed >> 33) % candidates.count

            if startIdx == targetIdx { continue }

            let start = candidates[startIdx]
            let target = candidates[targetIdx]

            if let path = graph.shortestPath(from: start, to: target),
               attempt >= 200 || (3...8).contains(path.count) {
                return Puzzle(
                    start: start,
                    target: target,
                    optimalLength: path.count,
                    difficulty: difficulty
                )
            }
        }

        return nil
    }
}
