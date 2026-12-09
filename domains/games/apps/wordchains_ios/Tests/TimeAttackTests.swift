import XCTest
@testable import WordChains

// A Time Attack sprint on a clock the test holds: every call takes `now`.
final class TimeAttackTests: XCTestCase {
    private var defaults: UserDefaults!
    private let t0 = ContinuousClock.now

    override func setUp() {
        defaults = isolatedDefaults()
    }

    private func at(_ seconds: Double) -> ContinuousClock.Instant { t0 + .milliseconds(Int(seconds * 1000)) }

    /// A sprint on CAT → DOG, with a generator to deal the next puzzles from.
    private func sprint() -> GameState {
        let words = ["cat", "cot", "cog", "dog", "dat", "dot", "cab"]
        let edges = words.map { word in
            words.indices.filter { GameState.isOneLetterAway(word, words[$0]) }
        }
        let graph = WordGraph(nodes: words, edges: edges)
        let game = GameState(defaults: defaults, generator: PuzzleGenerator(graph: graph))
        game.graph = graph
        game.startNewGame(mode: .timeAttack, difficulty: .easy, now: t0)
        deal(game)
        return game
    }

    private func deal(_ game: GameState) {
        game.currentPuzzle = Puzzle(start: "cat", target: "dog", optimalLength: 4, difficulty: .easy)
        game.chain = ["cat"]
    }

    private func solve(_ game: GameState, at seconds: Double) {
        XCTAssertEqual(game.submitWord("cot", now: at(seconds)), .valid)
        XCTAssertEqual(game.submitWord("cog", now: at(seconds)), .valid)
        XCTAssertEqual(game.submitWord("dog", now: at(seconds)), .reachedTarget)
    }

    // MARK: - The clock

    func testTheClockCountsDownFromTwoMinutesAndReadsZeroOnlyAtTheDeadline() {
        let game = sprint()
        XCTAssertEqual(game.timeAttackSeconds, 120)
        game.tick(now: at(0.2))
        XCTAssertEqual(game.timeAttackSeconds, 120, "119.8s left reads as 120")
        game.tick(now: at(30))
        XCTAssertEqual(game.timeAttackSeconds, 90)
        game.tick(now: at(119.9))
        XCTAssertEqual(game.timeAttackSeconds, 1)
        XCTAssertNil(game.timeAttackSummary)
        game.tick(now: at(120))
        XCTAssertEqual(game.timeAttackSeconds, 0)
        XCTAssertNotNil(game.timeAttackSummary)
        XCTAssertEqual(GameState(defaults: defaults).puzzlesSolved, 0)
        XCTAssertEqual(GameState(defaults: defaults).totalScore, 0)
    }

    func testTheSprintIsLongerForLongerWords() {
        XCTAssertEqual(TimeAttack(startingAt: t0, difficulty: .easy).remaining(at: t0), .seconds(120))
        XCTAssertEqual(TimeAttack(startingAt: t0, difficulty: .medium).remaining(at: t0), .seconds(150))
        XCTAssertEqual(TimeAttack(startingAt: t0, difficulty: .hard).remaining(at: t0), .seconds(210))
    }

    func testAHardSprintRunsForThreeAndAHalfMinutes() {
        let words = ["stare", "store", "stone", "shone", "shine"]
        let edges = words.map { word in words.indices.filter { GameState.isOneLetterAway(word, words[$0]) } }
        let graph = WordGraph(nodes: words, edges: edges)
        let game = GameState(defaults: defaults, generator: PuzzleGenerator(graph: graph))
        game.graph = graph
        game.startNewGame(mode: .timeAttack, difficulty: .hard, now: t0)
        XCTAssertEqual(game.timeAttackSeconds, 210)
        game.tick(now: at(180))
        XCTAssertNil(game.timeAttackSummary)
        game.tick(now: at(210))
        XCTAssertNotNil(game.timeAttackSummary)
    }

    func testASprintHasNoHints() {
        let game = sprint()
        XCTAssertFalse(game.hintsAllowed)
        XCTAssertNil(game.requestHint())
        XCTAssertNil(game.lastResult, "No dead-end message: there is a route, just no hint")
        var entry = WordEntry()
        entry.change(to: "c", in: game)
        entry.hint(in: game)
        XCTAssertEqual(entry.text, "c")
        XCTAssertEqual(game.chain, ["cat"])
    }

    func testSuspensionDoesNotPauseTheSprint() {
        // Suspended, the app stops ticking; the time still counts.
        let game = sprint()
        game.tick(now: at(10))
        game.tick(now: at(40))
        XCTAssertEqual(game.timeAttackSeconds, 80)
        XCTAssertNil(game.timeAttackSummary)
    }

    func testReturningAfterTheDeadlineEndsTheSprintOnTheFirstMove() {
        // Back from the background, a word can beat the first tick.
        let game = sprint()
        XCTAssertEqual(game.submitWord("cot", now: at(10)), .valid)
        XCTAssertEqual(game.submitWord("cog", now: at(300)), .timeUp)
        XCTAssertEqual(game.chain, ["cat", "cot"])
        XCTAssertEqual(game.timeAttackSummary, TimeAttackSummary(solved: 0, score: 0, best: 0, isNewBest: false))
        XCTAssertEqual(game.feedbackMessage, "Time's up")
    }

    // MARK: - Moves at the deadline

    func testTimeoutDuringTypingRefusesTheWordAndEveryMoveAfter() {
        let game = sprint()
        XCTAssertEqual(game.submitWord("cot", now: at(20)), .valid)
        game.tick(now: at(120))
        XCTAssertEqual(game.submitWord("cog", now: at(120)), .timeUp)
        XCTAssertFalse(game.canUndo)
        game.undo()
        XCTAssertNil(game.requestHint())
        XCTAssertEqual(game.chain, ["cat", "cot"])
    }

    func testASolveJustBeforeTheDeadlineCountsAndOneAtItDoesNot() {
        let early = sprint()
        XCTAssertEqual(early.submitWord("cot", now: at(50)), .valid)
        XCTAssertEqual(early.submitWord("cog", now: at(50)), .valid)
        XCTAssertEqual(early.submitWord("dog", now: at(119.999)), .reachedTarget)
        early.tick(now: at(120))
        XCTAssertEqual(early.timeAttackSummary, TimeAttackSummary(solved: 1, score: 150, best: 150, isNewBest: true))

        let late = sprint()
        XCTAssertEqual(late.submitWord("cot", now: at(50)), .valid)
        XCTAssertEqual(late.submitWord("cog", now: at(50)), .valid)
        XCTAssertEqual(late.submitWord("dog", now: at(120)), .timeUp)
        XCTAssertEqual(late.timeAttackSummary, TimeAttackSummary(solved: 0, score: 0, best: 150, isNewBest: false), "The early sprint set the best")
        let relaunched = GameState(defaults: defaults)
        XCTAssertEqual(relaunched.puzzlesSolved, 1)
        XCTAssertEqual(relaunched.totalScore, 150)
    }

    // MARK: - Advancing

    func testASolveCelebratesThenAdvancesKeepingTimeAndScore() {
        let game = sprint()
        solve(game, at: 10)
        let solved = game.currentPuzzle?.id
        XCTAssertTrue(game.isComplete)
        XCTAssertNil(game.requestHint())
        XCTAssertEqual(game.lastResult, .reachedTarget, "No dead-end message while celebrating")
        XCTAssertEqual(game.submitWord("cot", now: at(10.2)), .gameComplete)

        game.tick(now: at(10.5))
        XCTAssertEqual(game.currentPuzzle?.id, solved, "Still celebrating")

        game.tick(now: at(10.8))
        XCTAssertNotEqual(game.currentPuzzle?.id, solved)
        XCTAssertFalse(game.isComplete)
        XCTAssertEqual(game.chain.count, 1)
        XCTAssertEqual(game.chain.first, game.currentPuzzle?.start)
        XCTAssertEqual(game.score, 0)
        XCTAssertEqual(game.timeAttack?.solved, 1)
        XCTAssertEqual(game.timeAttack?.score, 150)
        XCTAssertEqual(game.timeAttackSeconds, 110)

        deal(game)
        solve(game, at: 20)
        XCTAssertEqual(game.timeAttack?.solved, 2)
        XCTAssertEqual(game.timeAttack?.score, 300)
    }

    func testTheSprintKeepsEverySolvedChainInOrderPastTheDeadline() {
        let game = sprint()
        XCTAssertEqual(game.timeAttack?.chains, [])
        solve(game, at: 10)
        game.tick(now: at(10.8))
        game.currentPuzzle = Puzzle(start: "dog", target: "cat", optimalLength: 4, difficulty: .easy)
        game.chain = ["dog"]
        XCTAssertEqual(game.submitWord("dot", now: at(20)), .valid)
        XCTAssertEqual(game.submitWord("cot", now: at(20)), .valid)
        XCTAssertEqual(game.submitWord("cat", now: at(20)), .reachedTarget)
        game.tick(now: at(20.8))
        XCTAssertFalse(game.isComplete, "A new puzzle is in play")

        game.tick(now: at(120))
        XCTAssertNotNil(game.timeAttackSummary)
        XCTAssertEqual(game.timeAttack?.chains, [["cat", "cot", "cog", "dog"], ["dog", "dot", "cot", "cat"]])
    }

    func testTheDeadlineCancelsAPendingAdvance() {
        let game = sprint()
        solve(game, at: 119.5)
        let solved = game.currentPuzzle?.id
        game.tick(now: at(121))
        XCTAssertEqual(game.currentPuzzle?.id, solved)
        XCTAssertTrue(game.isComplete)
        XCTAssertEqual(game.timeAttackSummary, TimeAttackSummary(solved: 1, score: 150, best: 150, isNewBest: true))
    }

    func testWithNoPuzzleToDealTheSprintStillEndsAndCountsTheSolve() {
        let empty = PuzzleGenerator(graph: WordGraph(nodes: [], edges: []))
        let game = GameState(defaults: defaults, generator: empty)
        game.graph = sprint().graph
        game.currentMode = .timeAttack
        game.difficulty = .easy
        game.timeAttack = TimeAttack(startingAt: t0, difficulty: .easy)
        deal(game)
        solve(game, at: 10)
        game.tick(now: at(11))
        XCTAssertTrue(game.isComplete)
        game.tick(now: at(120))
        XCTAssertEqual(game.timeAttackSummary, TimeAttackSummary(solved: 1, score: 150, best: 150, isNewBest: true))
    }

    // MARK: - Skipping

    func testASkipCostsFiftyPointsAndDealsTheNextPuzzleAtOnce() {
        let game = sprint()
        solve(game, at: 10)
        game.tick(now: at(10.8))
        let skipped = game.currentPuzzle?.id
        XCTAssertTrue(game.canSkip)
        XCTAssertTrue(game.skip(now: at(12)))
        XCTAssertNotEqual(game.currentPuzzle?.id, skipped)
        XCTAssertEqual(game.chain, [game.currentPuzzle?.start].compactMap { $0 })
        XCTAssertFalse(game.isComplete)
        XCTAssertEqual(game.timeAttack?.score, 100)
        XCTAssertEqual(game.timeAttack?.solved, 1, "A skip is not a solve")
        XCTAssertEqual(game.timeAttack?.chains.count, 1, "Nor is its chain listed")
        XCTAssertEqual(game.lastResult, .skipped)
        XCTAssertEqual(game.feedbackMessage, "Skipped, −50 points. 1 skip left")
    }

    func testASkipMidChainStartsTheNextPuzzleClean() {
        let game = sprint()
        XCTAssertEqual(game.submitWord("cot", now: at(1)), .valid)
        XCTAssertTrue(game.skip(now: at(2)))
        XCTAssertEqual(game.chain, [game.currentPuzzle?.start].compactMap { $0 })
    }

    func testASkipCostsFiftyEvenBelowZero() {
        let game = sprint()
        XCTAssertTrue(game.skip(now: at(1)))
        XCTAssertTrue(game.skip(now: at(2)))
        XCTAssertEqual(game.timeAttack?.score, -100, "Otherwise a sprint opens with free rerolls")
        game.tick(now: at(120))
        XCTAssertEqual(game.timeAttackSummary, TimeAttackSummary(solved: 0, score: -100, best: 0, isNewBest: false))
    }

    func testASprintHasTwoSkips() {
        let game = sprint()
        XCTAssertEqual(game.timeAttack?.skipsLeft, 2)
        XCTAssertTrue(game.skip(now: at(1)))
        XCTAssertEqual(game.feedbackMessage, "Skipped, −50 points. 1 skip left")
        XCTAssertTrue(game.skip(now: at(2)))
        XCTAssertEqual(game.feedbackMessage, "Skipped, −50 points. No skips left")
        let kept = game.currentPuzzle?.id
        XCTAssertFalse(game.canSkip)
        XCTAssertFalse(game.skip(now: at(3)))
        XCTAssertEqual(game.currentPuzzle?.id, kept)
        XCTAssertEqual(game.timeAttack?.score, -100)
    }

    func testANewSprintHasItsSkipsBack() {
        let game = sprint()
        XCTAssertTrue(game.skip(now: at(1)))
        XCTAssertTrue(game.skip(now: at(2)))
        game.startNewGame(mode: .timeAttack, difficulty: .easy, now: at(3))
        XCTAssertEqual(game.timeAttack?.skipsLeft, 2)
        XCTAssertTrue(game.canSkip)
    }

    func testNoSkipWhileASolveIsCelebrated() {
        let game = sprint()
        solve(game, at: 10)
        let solved = game.currentPuzzle?.id
        XCTAssertFalse(game.canSkip)
        XCTAssertFalse(game.skip(now: at(10.2)))
        XCTAssertEqual(game.currentPuzzle?.id, solved)
        XCTAssertEqual(game.timeAttack?.score, 150)
    }

    func testASkipPastTheDeadlineEndsTheSprintInstead() {
        let game = sprint()
        solve(game, at: 10)
        game.tick(now: at(10.8))
        XCTAssertFalse(game.skip(now: at(120)))
        XCTAssertEqual(game.timeAttackSummary, TimeAttackSummary(solved: 1, score: 150, best: 150, isNewBest: true))
    }

    func testWithNoPuzzleToDealASkipCostsNothing() {
        let empty = PuzzleGenerator(graph: WordGraph(nodes: [], edges: []))
        let game = GameState(defaults: defaults, generator: empty)
        game.currentMode = .timeAttack
        game.difficulty = .easy
        game.timeAttack = TimeAttack(startingAt: t0, difficulty: .easy)
        deal(game)
        game.timeAttack?.solve(chain: ["cat", "dog"], points: 150, at: t0)
        game.timeAttack?.advanced()
        XCTAssertTrue(game.canSkip)
        XCTAssertFalse(game.skip(now: at(1)))
        XCTAssertEqual(game.timeAttack?.score, 150)
        XCTAssertEqual(game.currentPuzzle?.start, "cat")
        XCTAssertNil(game.lastResult)
    }

    func testASkipDoesNotResetTheClock() {
        let game = sprint()
        game.tick(now: at(30))
        XCTAssertTrue(game.skip(now: at(30)))
        game.tick(now: at(30))
        XCTAssertEqual(game.timeAttackSeconds, 90)
        game.tick(now: at(120))
        XCTAssertNotNil(game.timeAttackSummary)
    }

    func testOnlyASprintCanBeSkipped() {
        let game = sprint()
        game.startNewGame(mode: .quickPlay, difficulty: .easy, now: at(0))
        let puzzle = game.currentPuzzle?.id
        XCTAssertFalse(game.canSkip)
        XCTAssertFalse(game.skip(now: at(1)))
        XCTAssertEqual(game.currentPuzzle?.id, puzzle)
    }

    func testDailyChallengeCannotBeSkipped() {
        let game = sprint()
        XCTAssertTrue(game.startNewGame(mode: .dailyChallenge, difficulty: .easy, now: at(0)))
        deal(game)
        XCTAssertFalse(game.canSkip)
        XCTAssertFalse(game.skip(now: at(1)))
        XCTAssertEqual(game.currentPuzzle?.start, "cat")
        XCTAssertEqual(game.chain, ["cat"])
    }

    // MARK: - The summary and the best

    func testTheSummaryIsRecordedOnceAndKeepsTheBest() {
        let game = sprint()
        solve(game, at: 10)
        game.tick(now: at(120))
        XCTAssertEqual(game.timeAttackSummary, TimeAttackSummary(solved: 1, score: 150, best: 150, isNewBest: true))
        game.tick(now: at(121))
        _ = game.submitWord("cot", now: at(122))
        XCTAssertEqual(
            game.timeAttackSummary, TimeAttackSummary(solved: 1, score: 150, best: 150, isNewBest: true),
            "Finishing again must not re-record"
        )
        XCTAssertEqual(TimeAttackBests(defaults: defaults).best(for: .easy), 150)

        // Beat your best: a fresh sprint, and a lower score keeps the best.
        game.startNewGame(mode: .timeAttack, difficulty: .easy, now: at(130))
        XCTAssertNil(game.timeAttackSummary)
        XCTAssertEqual(game.timeAttack?.solved, 0)
        XCTAssertEqual(game.timeAttack?.score, 0)
        XCTAssertEqual(game.timeAttackSeconds, 120)
        game.tick(now: at(250))
        XCTAssertEqual(game.timeAttackSummary, TimeAttackSummary(solved: 0, score: 0, best: 150, isNewBest: false))
    }

    func testBestsAreKeptPerDifficulty() {
        let bests = TimeAttackBests(defaults: defaults)
        XCTAssertTrue(bests.record(solved: 2, score: 300, for: .easy).isNewBest)
        XCTAssertEqual(bests.best(for: .hard), 0)
        XCTAssertTrue(bests.record(solved: 1, score: 100, for: .hard).isNewBest)
        XCTAssertFalse(bests.record(solved: 2, score: 300, for: .easy).isNewBest, "A tie is not a new best")
    }

    func testBestsAreKeyedByWordAndSprintLength() {
        _ = TimeAttackBests(defaults: defaults).record(solved: 1, score: 150, for: .easy)
        XCTAssertEqual(defaults.integer(forKey: "timeAttackBest.3.120s"), 150)
    }

    func testABestFromASprintOfAnotherLengthDoesNotCount() {
        let previousKeys: [(Difficulty, String)] = [
            (.easy, "timeAttackBest.3.90s"),
            (.medium, "timeAttackBest.4.120s"),
            (.hard, "timeAttackBest.5.180s"),
        ]
        for (_, key) in previousKeys {
            defaults.set(900, forKey: key)
        }
        defaults.set(800, forKey: "timeAttackBest.3")

        let bests = TimeAttackBests(defaults: defaults)
        for (difficulty, key) in previousKeys {
            XCTAssertEqual(bests.best(for: difficulty), 0)
            XCTAssertEqual(defaults.integer(forKey: key), 900)
        }
        XCTAssertEqual(defaults.integer(forKey: "timeAttackBest.3"), 800)
    }

    func testBeatingAStandingBestReplacesIt() {
        let bests = TimeAttackBests(defaults: defaults)
        _ = bests.record(solved: 1, score: 150, for: .medium)
        XCTAssertEqual(
            bests.record(solved: 2, score: 300, for: .medium),
            TimeAttackSummary(solved: 2, score: 300, best: 300, isNewBest: true)
        )
        XCTAssertEqual(bests.best(for: .medium), 300)
    }

    // MARK: - Leaving and restarting

    func testRestartingDropsTheOldSprintsPendingAdvance() {
        let game = sprint()
        solve(game, at: 10)
        game.startNewGame(mode: .timeAttack, difficulty: .easy, now: at(10.1))
        deal(game)
        let fresh = game.currentPuzzle?.id
        XCTAssertEqual(game.submitWord("cot", now: at(10.5)), .valid)
        game.tick(now: at(11))
        XCTAssertEqual(game.currentPuzzle?.id, fresh)
        XCTAssertEqual(game.chain, ["cat", "cot"])
        XCTAssertEqual(game.timeAttack?.solved, 0)
        XCTAssertEqual(game.timeAttack?.score, 0)
        XCTAssertEqual(game.timeAttackSeconds, 120, "119.1s left on the new clock")
    }

    func testRestartingBeforeTheDeadlineDoesNotRecordABest() {
        let game = sprint()
        solve(game, at: 10)
        game.startNewGame(mode: .timeAttack, difficulty: .easy, now: at(20))
        game.tick(now: at(30))
        XCTAssertNil(game.timeAttackSummary)
        XCTAssertEqual(TimeAttackBests(defaults: defaults).best(for: .easy), 0, "A sprint left unfinished doesn't count")
        XCTAssertEqual(GameState(defaults: defaults).totalScore, 150, "The completed puzzle still counts")
    }

    func testTheUITestSwitchKeepsHintsInASprint() {
        let words = ["cat", "cot", "cog", "dog"]
        let edges = words.map { word in words.indices.filter { GameState.isOneLetterAway(word, words[$0]) } }
        let graph = WordGraph(nodes: words, edges: edges)
        let game = GameState(defaults: defaults, generator: PuzzleGenerator(graph: graph), sprintHints: true)
        game.graph = graph
        game.startNewGame(mode: .timeAttack, difficulty: .easy, now: t0)
        deal(game)
        XCTAssertTrue(game.hintsAllowed)
        XCTAssertEqual(game.requestHint(), "cot")
    }

    func testQuickPlayKeepsHints() {
        let game = sprint()
        game.startNewGame(mode: .quickPlay, difficulty: .easy, now: at(0))
        deal(game)
        XCTAssertTrue(game.hintsAllowed)
        XCTAssertEqual(game.requestHint(), "cot")
    }

    func testDailyChallengeHasNoHintsEvenWithTheSprintTestSwitch() {
        let fixture = sprint()
        let game = GameState(defaults: defaults, generator: fixture.generator, sprintHints: true)
        game.graph = fixture.graph
        XCTAssertTrue(game.startNewGame(mode: .dailyChallenge, difficulty: .easy, now: at(0)))
        deal(game)
        XCTAssertFalse(game.hintsAllowed)
        XCTAssertNil(game.requestHint())
        XCTAssertNil(game.lastResult)

        var entry = WordEntry()
        entry.change(to: "c", in: game)
        entry.hint(in: game)
        XCTAssertEqual(entry.text, "c")
        XCTAssertEqual(game.chain, ["cat"])
    }

    func testOtherModesHaveNoClock() {
        let game = sprint()
        game.startNewGame(mode: .quickPlay, difficulty: .easy, now: at(0))
        deal(game)
        game.tick(now: at(500))
        solve(game, at: 500)
        XCTAssertNil(game.timeAttack)
        XCTAssertNil(game.timeAttackSummary)
        XCTAssertEqual(game.score, 150)
    }
}
