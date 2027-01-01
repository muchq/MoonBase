import Foundation
import SwiftUI

enum GameMode: String, CaseIterable, Identifiable {
    case quickPlay = "Quick Play"
    case dailyChallenge = "Daily Challenge"
    case timeAttack = "Time Attack"

    var id: String { rawValue }

    var iconName: String {
        switch self {
        case .quickPlay: "shuffle"
        case .dailyChallenge: "calendar"
        case .timeAttack: "timer"
        }
    }
}

enum Difficulty: Int, Codable, CaseIterable, Identifiable {
    case easy = 3
    case medium = 4
    case hard = 5

    var id: Int { rawValue }

    var label: String {
        switch self {
        case .easy: "Easy"
        case .medium: "Medium"
        case .hard: "Hard"
        }
    }

    var letterCount: Int { rawValue }

    var color: Color {
        switch self {
        case .easy: Theme.chainStart
        case .medium: Theme.warningOrange
        case .hard: Theme.errorRed
        }
    }
}

struct Puzzle: Identifiable {
    let id = UUID()
    let start: String
    let target: String
    /// Words in the shortest chain, both ends included.
    let optimalLength: Int
    let difficulty: Difficulty

    /// Moves in the shortest chain.
    var optimalSteps: Int { optimalLength - 1 }
}

enum InputResult {
    case valid
    case notInDictionary
    case notOneLetterAway
    case alreadyUsed
    case wrongLength
    case reachedTarget
    case gameComplete
    case noRoute
    case timeUp
    /// A Time Attack puzzle passed over for the next, at a cost.
    case skipped
}

private struct SoloStats: Codable {
    var puzzlesSolved = 0
    var optimalSolves = 0
    var bestStreak = 0
    var totalScore = 0
    var dailyResults: [String: PuzzleResult] = [:]
    /// Unfinished dailies' chains, by `DailyChallenge.storageKey`.
    var dailyProgress: [String: [String]] = [:]

    init() {}

    init(from decoder: any Decoder) throws {
        let fields = try decoder.container(keyedBy: CodingKeys.self)
        puzzlesSolved = try fields.decodeIfPresent(Int.self, forKey: .puzzlesSolved) ?? 0
        optimalSolves = try fields.decodeIfPresent(Int.self, forKey: .optimalSolves) ?? 0
        bestStreak = try fields.decodeIfPresent(Int.self, forKey: .bestStreak) ?? 0
        totalScore = try fields.decodeIfPresent(Int.self, forKey: .totalScore) ?? 0
        dailyResults = try fields.decodeIfPresent([String: PuzzleResult].self, forKey: .dailyResults) ?? [:]
        dailyProgress = try fields.decodeIfPresent([String: [String]].self, forKey: .dailyProgress) ?? [:]
    }

    mutating func recordSolve(score: Int, isOptimal: Bool, sessionStreak: Int) {
        puzzlesSolved += 1
        if isOptimal { optimalSolves += 1 }
        bestStreak = max(bestStreak, sessionStreak)
        totalScore += score
    }
}

@Observable
final class GameState {
    private static let soloStatsKey = "soloStats"
    private let defaults: UserDefaults
    private var soloStats: SoloStats
    private var activeDailyChallenge: DailyChallenge?

    var graph: WordGraph?
    var isLoading = true

    var currentMode: GameMode = .quickPlay
    var difficulty: Difficulty = .medium
    var currentPuzzle: Puzzle?
    var chain: [String] = []
    var isComplete = false

    /// Moves the player has made: the chain less its start word.
    var stepsTaken: Int { chain.count - 1 }
    /// Moves in the current puzzle's shortest chain; 0 with no puzzle.
    var optimalSteps: Int { currentPuzzle?.optimalSteps ?? 0 }
    var score = 0
    var totalScore: Int { soloStats.totalScore }
    /// Puzzles solved in this app session.
    private(set) var streak = 0
    var bestStreak: Int { soloStats.bestStreak }
    var puzzlesSolved: Int { soloStats.puzzlesSolved }
    var optimalSolves: Int { soloStats.optimalSolves }
    var puzzleResult: PuzzleResult {
        PuzzleResult(chain: chain, optimalSteps: optimalSteps, score: score, dailyChallenge: activeDailyChallenge)
    }

    // Time attack: the sprint in play, and its summary once time is up.
    var timeAttack: TimeAttack?
    var timeAttackSummary: TimeAttackSummary?
    /// The sprint's clock as the bar shows it; `tick` keeps it current.
    private(set) var timeAttackSeconds = 0
    let bests: TimeAttackBests

    // Animation triggers
    var lastResult: InputResult?
    var showInvalidShake = false

    private(set) var generator: PuzzleGenerator?

    /// Hints in a sprint too. Players never get them; UI tests launch with
    /// `-sprintHints` so they can solve a sprint puzzle on a simulator.
    let sprintHints: Bool

    init(defaults: UserDefaults = .standard, generator: PuzzleGenerator? = nil, sprintHints: Bool = false) {
        self.defaults = defaults
        self.bests = TimeAttackBests(defaults: defaults)
        self.soloStats = defaults.data(forKey: Self.soloStatsKey).flatMap {
            try? PropertyListDecoder().decode(SoloStats.self, from: $0)
        } ?? SoloStats()
        self.generator = generator
        self.sprintHints = sprintHints
    }

    func loadGraph() {
        isLoading = true
        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let graph = WordGraph.loadBundled()
            let generator = graph.map { PuzzleGenerator.bundled(graph: $0) }
            DispatchQueue.main.async {
                self?.graph = graph
                self?.generator = generator
                self?.isLoading = false
            }
        }
    }

    func dailyResult(difficulty: Difficulty, date: Date = .now, calendar: Calendar = .current) -> PuzzleResult? {
        let challenge = DailyChallenge(date: date, difficulty: difficulty, calendar: calendar)
        return soloStats.dailyResults[challenge.storageKey]
    }

    /// Whether that day's daily has moves played and is not yet solved.
    func dailyInProgress(difficulty: Difficulty, date: Date = .now, calendar: Calendar = .current) -> Bool {
        let challenge = DailyChallenge(date: date, difficulty: difficulty, calendar: calendar)
        return soloStats.dailyProgress[challenge.storageKey] != nil
    }

    /// For a daily still open after its day has ended: that it still counts
    /// for the day it was started. Nil otherwise.
    func dayChangeNote(now: Date = .now, calendar: Calendar = .current, locale: Locale = .current) -> String? {
        guard currentMode == .dailyChallenge, !isComplete, let challenge = activeDailyChallenge,
              DailyChallenge(date: now, difficulty: challenge.difficulty, calendar: calendar).day != challenge.day,
              let started = try? Date.ISO8601FormatStyle(timeZone: .gmt).year().month().day().parse(challenge.day)
        else { return nil }
        var style = Date.FormatStyle(locale: locale, timeZone: .gmt).month(.abbreviated).day()
        style.calendar = Calendar(identifier: .gregorian)
        return "A new Daily is ready. Finish this one here to count it for \(started.formatted(style))."
    }

    @discardableResult
    func startNewGame(
        mode: GameMode, difficulty: Difficulty, now: ContinuousClock.Instant = .now,
        date: Date = .now, calendar: Calendar = .current
    ) -> Bool {
        guard let generator else { return false }
        let challenge: DailyChallenge?
        let puzzle: Puzzle?
        switch mode {
        case .dailyChallenge:
            let daily = DailyChallenge(date: date, difficulty: difficulty, calendar: calendar)
            guard soloStats.dailyResults[daily.storageKey] == nil else { return false }
            challenge = daily
            puzzle = generator.dailyPuzzle(for: daily)
        case .quickPlay, .timeAttack:
            challenge = nil
            puzzle = generator.randomPuzzle(difficulty: difficulty)
        }
        guard let puzzle else { return false }

        activeDailyChallenge = challenge
        self.currentMode = mode
        self.difficulty = difficulty
        self.isComplete = false
        self.score = 0
        self.lastResult = nil
        self.timeAttack = nil
        self.timeAttackSummary = nil

        self.currentPuzzle = puzzle
        self.chain = [puzzle.start]
        if let challenge, let saved = soloStats.dailyProgress[challenge.storageKey] {
            if let graph, Self.canResume(saved, on: puzzle, in: graph) {
                self.chain = saved
            } else {
                // The day's puzzle or words changed under it, as a new word list can.
                soloStats.dailyProgress[challenge.storageKey] = nil
                saveStats()
            }
        }

        if mode == .timeAttack {
            timeAttack = TimeAttack(startingAt: now, difficulty: difficulty)
            timeAttackSeconds = TimeAttack.seconds(TimeAttack.length(for: difficulty))
        }
        return true
    }

    func submitWord(_ word: String, now: ContinuousClock.Instant = .now) -> InputResult {
        if let sprint = timeAttack, sprint.isOver(at: now) {
            finishTimeAttack()
            return .timeUp
        }
        guard !isComplete else { return .gameComplete }
        let normalized = word.lowercased().trimmingCharacters(in: .whitespaces)
        guard let puzzle = currentPuzzle, let graph else { return .notInDictionary }
        guard let lastWord = chain.last else { return .notInDictionary }

        if normalized.count != puzzle.difficulty.letterCount {
            lastResult = .wrongLength
            showInvalidShake = true
            return .wrongLength
        }

        if chain.contains(normalized) {
            lastResult = .alreadyUsed
            showInvalidShake = true
            return .alreadyUsed
        }

        if !graph.contains(normalized) {
            lastResult = .notInDictionary
            showInvalidShake = true
            return .notInDictionary
        }

        if !Self.isOneLetterAway(lastWord, normalized) {
            lastResult = .notOneLetterAway
            showInvalidShake = true
            return .notOneLetterAway
        }

        chain.append(normalized)
        showInvalidShake = false

        if normalized == puzzle.target {
            completeRound(now: now)
            lastResult = .reachedTarget
            return .reachedTarget
        }

        saveDailyProgress()
        lastResult = .valid
        return .valid
    }

    func hint() -> String? {
        guard !isComplete, let puzzle = currentPuzzle, let graph, let lastWord = chain.last else { return nil }
        guard let path = graph.shortestPath(from: lastWord, to: puzzle.target, avoiding: Set(chain.dropLast())) else { return nil }
        return path.count > 1 ? path[1] : nil
    }

    var hintsAllowed: Bool {
        switch currentMode {
        case .quickPlay: true
        case .dailyChallenge: false
        case .timeAttack: sprintHints
        }
    }

    /// `hint()`, with a message when the current ladder has no route.
    func requestHint() -> String? {
        guard hintsAllowed, !isComplete else { return nil }
        let next = hint()
        lastResult = next == nil ? .noRoute : nil
        showInvalidShake = false
        return next
    }

    var canUndo: Bool { !isComplete && chain.count > 1 }

    func undo() {
        guard canUndo else { return }
        chain.removeLast()
        lastResult = nil
        showInvalidShake = false
        saveDailyProgress()
    }

    /// Keeps an unfinished daily's chain, so a kill mid-play loses nothing,
    /// and drops other days' progress, which can no longer be resumed.
    private func saveDailyProgress() {
        guard let challenge = activeDailyChallenge, !isComplete else { return }
        soloStats.dailyProgress = soloStats.dailyProgress.filter { $0.key.hasPrefix(challenge.day + ".") }
        soloStats.dailyProgress[challenge.storageKey] = chain.count > 1 ? chain : nil
        saveStats()
    }

    private func saveStats() {
        if let data = try? PropertyListEncoder().encode(soloStats) {
            defaults.set(data, forKey: Self.soloStatsKey)
        }
    }

    private func completeRound(now: ContinuousClock.Instant) {
        guard let puzzle = currentPuzzle else { return }

        isComplete = true

        // Undo is intentionally free in every solo mode: reward the final
        // chain, not discarded exploration. Daily and Time Attack use the
        // same rule; multiplayer scoring is owned by the hub.
        let wordsUsed = chain.count
        let optimal = puzzle.optimalLength
        let isOptimal = wordsUsed == optimal

        // Scoring: base 100, bonus for optimal, penalty for extra steps
        let baseScore = 100
        let optimalBonus = isOptimal ? 50 : 0
        let stepPenalty = max(0, (wordsUsed - optimal)) * 10
        score = max(10, baseScore + optimalBonus - stepPenalty)
        streak += 1
        soloStats.recordSolve(score: score, isOptimal: isOptimal, sessionStreak: streak)
        if let challenge = activeDailyChallenge {
            soloStats.dailyResults[challenge.storageKey] = puzzleResult
            soloStats.dailyProgress[challenge.storageKey] = nil
        }
        saveStats()

        timeAttack?.solve(chain: chain, points: score, at: now)
    }

    // MARK: - Time Attack

    /// Moves the sprint along: ends it at the deadline, else brings on the
    /// next puzzle once a solve's celebration is over. The deadline is
    /// checked first, so it cancels an advance that falls due with it.
    func tick(now: ContinuousClock.Instant = .now) {
        guard let sprint = timeAttack, timeAttackSummary == nil else { return }
        if sprint.isOver(at: now) {
            finishTimeAttack()
            return
        }
        // Observation notifies on every set; redraw the bar once a second.
        let seconds = TimeAttack.seconds(sprint.remaining(at: now))
        if seconds != timeAttackSeconds { timeAttackSeconds = seconds }
        if let advanceAt = sprint.advanceAt, now >= advanceAt {
            nextTimeAttackPuzzle()
        }
    }

    var canSkip: Bool { (timeAttack?.skipsLeft ?? 0) > 0 && !isComplete }

    /// Passes over the sprint's puzzle in play for the next one, at a cost.
    /// Not while a solve is celebrated, nor once time is up or the sprint's
    /// skips are spent, nor when there is no next puzzle to deal.
    @discardableResult
    func skip(now: ContinuousClock.Instant = .now) -> Bool {
        guard canSkip, let sprint = timeAttack else { return false }
        if sprint.isOver(at: now) {
            finishTimeAttack()
            return false
        }
        guard let puzzle = generator?.randomPuzzle(difficulty: difficulty) else { return false }
        timeAttack?.skip()
        deal(puzzle)
        lastResult = .skipped
        return true
    }

    private func nextTimeAttackPuzzle() {
        timeAttack?.advanced()
        guard let puzzle = generator?.randomPuzzle(difficulty: difficulty) else { return }
        deal(puzzle)
    }

    private func deal(_ puzzle: Puzzle) {
        currentPuzzle = puzzle
        chain = [puzzle.start]
        isComplete = false
        score = 0
        lastResult = nil
        showInvalidShake = false
    }

    private func finishTimeAttack() {
        guard let sprint = timeAttack, timeAttackSummary == nil else { return }
        timeAttackSeconds = 0
        isComplete = true
        lastResult = .timeUp
        timeAttackSummary = bests.record(solved: sprint.solved, score: sprint.score, for: difficulty)
    }

    /// Whether a saved chain is still a legal unfinished ladder for the puzzle:
    /// from its start, every word in the graph and one letter from the last,
    /// and the target not yet reached.
    static func canResume(_ chain: [String], on puzzle: Puzzle, in graph: WordGraph) -> Bool {
        chain.first == puzzle.start
            && !chain.contains(puzzle.target)
            && Set(chain).count == chain.count
            && chain.allSatisfy { graph.contains($0) }
            && zip(chain, chain.dropFirst()).allSatisfy { isOneLetterAway($0, $1) }
    }

    static func isOneLetterAway(_ a: String, _ b: String) -> Bool {
        guard a.count == b.count else { return false }
        var diff = 0
        for (c1, c2) in zip(a, b) {
            if c1 != c2 { diff += 1 }
        }
        return diff == 1
    }

    var feedbackMessage: String {
        switch lastResult {
        case .notInDictionary: return "Not in dictionary"
        case .notOneLetterAway: return "Change exactly one letter"
        case .alreadyUsed: return "Already in the chain"
        case .wrongLength: return "Must be \(difficulty.letterCount) letters"
        case .gameComplete: return "Puzzle complete"
        case .noRoute: return "No unused route. Undo to try another path."
        case .timeUp: return "Time's up"
        case .skipped:
            let left = timeAttack?.skipsLeft ?? 0
            let remaining = left == 0 ? "No skips left" : left == 1 ? "1 skip left" : "\(left) skips left"
            return "Skipped, −\(TimeAttack.skipPenalty) points. \(remaining)"
        case .valid, .reachedTarget, .none: return ""
        }
    }
}
