import Foundation

/// One Time Attack sprint. The deadline is on the continuous clock, which
/// keeps counting while the app is suspended and the phone sleeps: leaving
/// the app never buys time, and coming back past the deadline ends the sprint.
struct TimeAttack {
    /// Longer words take longer to change, so they get a longer sprint.
    static func length(for difficulty: Difficulty) -> Duration {
        switch difficulty {
        case .easy: .seconds(120)
        case .medium: .seconds(150)
        case .hard: .seconds(210)
        }
    }
    /// How long a solved puzzle stays on screen before the next one.
    static let celebration: Duration = .milliseconds(800)

    let deadline: ContinuousClock.Instant
    private(set) var solved = 0
    private(set) var score = 0
    /// Each solved puzzle's chain, in the order they were solved.
    private(set) var chains: [[String]] = []
    /// When the solved puzzle gives way to the next; nil while one is in play.
    private(set) var advanceAt: ContinuousClock.Instant?

    init(startingAt now: ContinuousClock.Instant, difficulty: Difficulty) {
        deadline = now + Self.length(for: difficulty)
    }

    func isOver(at now: ContinuousClock.Instant) -> Bool { now >= deadline }

    func remaining(at now: ContinuousClock.Instant) -> Duration {
        max(.zero, now.duration(to: deadline))
    }

    /// Whole seconds as the clock reads them: 0 only once time is up.
    static func seconds(_ duration: Duration) -> Int {
        let (seconds, attoseconds) = duration.components
        return Int(seconds) + (attoseconds > 0 ? 1 : 0)
    }

    mutating func solve(chain: [String], points: Int, at now: ContinuousClock.Instant) {
        solved += 1
        score += points
        chains.append(chain)
        advanceAt = now + Self.celebration
    }

    /// Points a skip costs, even below zero: a free skip would let a sprint
    /// reroll for an easy puzzle.
    static let skipPenalty = 50
    /// Skips a sprint gets: a way past one bad puzzle or two, not a reroll.
    static let skipLimit = 2
    private(set) var skips = 0
    var skipsLeft: Int { max(0, Self.skipLimit - skips) }

    mutating func skip() {
        skips += 1
        score -= Self.skipPenalty
    }

    mutating func advanced() { advanceAt = nil }
}

/// The end-of-sprint screen's numbers.
struct TimeAttackSummary: Equatable {
    let solved: Int
    let score: Int
    /// The best including this sprint.
    let best: Int
    let isNewBest: Bool
}

/// Personal bests, one per word length and sprint length: points are not
/// comparable across either, so a change to a sprint's length starts afresh.
struct TimeAttackBests {
    var defaults: UserDefaults = .standard

    private func key(_ difficulty: Difficulty) -> String {
        let seconds = TimeAttack.seconds(TimeAttack.length(for: difficulty))
        return "timeAttackBest.\(difficulty.letterCount).\(seconds)s"
    }

    func best(for difficulty: Difficulty) -> Int { defaults.integer(forKey: key(difficulty)) }

    /// Records a finished sprint and says how it compares.
    func record(solved: Int, score: Int, for difficulty: Difficulty) -> TimeAttackSummary {
        let previous = best(for: difficulty)
        let isNewBest = score > previous
        if isNewBest { defaults.set(score, forKey: key(difficulty)) }
        return TimeAttackSummary(solved: solved, score: score, best: max(previous, score), isNewBest: isNewBest)
    }
}
