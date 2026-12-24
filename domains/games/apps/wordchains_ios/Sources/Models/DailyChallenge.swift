import Foundation

struct DailyChallenge: Codable, Hashable {
    let day: String
    let difficulty: Difficulty

    init(date: Date, difficulty: Difficulty, calendar: Calendar) {
        day = Date.ISO8601FormatStyle(timeZone: calendar.timeZone).year().month().day().format(date)
        self.difficulty = difficulty
    }

    var storageKey: String { "\(day).\(difficulty.letterCount)" }
}

struct PuzzleResult: Codable, Hashable {
    let chain: [String]
    let optimalSteps: Int
    let score: Int
    let dailyChallenge: DailyChallenge?

    var stepsTaken: Int { max(0, chain.count - 1) }
    var isOptimal: Bool { stepsTaken == optimalSteps }

    /// A shortest chain between the same words, offered after a daily solved
    /// in more moves than it needed; nil otherwise.
    func bestPath(in graph: WordGraph) -> [String]? {
        guard dailyChallenge != nil, !isOptimal, let start = chain.first, let target = chain.last else { return nil }
        return graph.shortestPath(from: start, to: target)
    }

    var shareTitle: String? {
        dailyChallenge.map { "Word Chains Daily Challenge · \($0.day) · \($0.difficulty.label)" }
    }

    var shareText: String? {
        guard let shareTitle else { return nil }
        let moves = stepsTaken == 1 ? "move" : "moves"
        let tiles = zip(chain, chain.dropFirst()).map { previous, next in
            zip(previous, next).map { before, after in
                before == after ? "⬜" : "🟩"
            }.joined()
        }.joined(separator: "\n")
        return """
        \(shareTitle)
        \(stepsTaken) \(moves) · \(score) points

        \(tiles)
        """
    }
}
