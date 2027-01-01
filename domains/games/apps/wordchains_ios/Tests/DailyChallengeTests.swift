import XCTest
@testable import WordChains

final class DailyChallengeTests: XCTestCase {
    private var utc: Calendar {
        var calendar = Calendar(identifier: .gregorian)
        calendar.timeZone = TimeZone(secondsFromGMT: 0)!
        return calendar
    }

    private let today = Date(timeIntervalSince1970: 1_700_000_000)

    private func makeGame(
        defaults: UserDefaults,
        words: [String] = ["cat", "cot", "cog", "dog", "cold", "cord", "card", "ward", "warm"]
    ) -> GameState {
        let edges = words.map { word in
            words.indices.filter { GameState.isOneLetterAway(word, words[$0]) }
        }
        let graph = WordGraph(nodes: words, edges: edges)
        let game = GameState(defaults: defaults, generator: PuzzleGenerator(graph: graph))
        game.graph = graph
        return game
    }

    private func solve(_ game: GameState) throws -> [String] {
        let puzzle = try XCTUnwrap(game.currentPuzzle)
        let path = try XCTUnwrap(game.graph?.shortestPath(from: puzzle.start, to: puzzle.target))
        for word in path.dropFirst().dropLast() {
            XCTAssertEqual(game.submitWord(word), .valid)
        }
        XCTAssertEqual(game.submitWord(puzzle.target), .reachedTarget)
        return path
    }

    func testCompletedDailyCannotBeReplayedForPointsAfterRelaunch() throws {
        let defaults = isolatedDefaults()
        let playing = makeGame(defaults: defaults)
        XCTAssertTrue(playing.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
        let chain = try solve(playing)
        XCTAssertFalse(playing.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))

        let relaunched = makeGame(defaults: defaults)
        XCTAssertFalse(relaunched.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
        XCTAssertNil(relaunched.currentPuzzle)
        XCTAssertEqual(relaunched.puzzlesSolved, 1)
        XCTAssertEqual(relaunched.totalScore, 150)
        let saved = try XCTUnwrap(relaunched.dailyResult(difficulty: .easy, date: today, calendar: utc))
        XCTAssertEqual(saved.chain, chain)
        XCTAssertEqual(saved.stepsTaken, chain.count - 1)
        XCTAssertEqual(saved.optimalSteps, saved.stepsTaken)
        XCTAssertEqual(saved.score, 150)
        XCTAssertEqual(saved.shareText, playing.puzzleResult.shareText)
    }

    func testShareHighlightsChangedPositionsAndHidesTheLetters() {
        let challenge = DailyChallenge(date: today, difficulty: .easy, calendar: utc)
        let chain = PuzzleResult(chain: ["cat", "cot", "cog", "dog"], optimalSteps: 3, score: 150, dailyChallenge: challenge)
        let samePositions = PuzzleResult(chain: ["bat", "bot", "bog", "dog"], optimalSteps: 3, score: 150, dailyChallenge: challenge)
        let differentPositions = PuzzleResult(chain: ["cat", "dat", "dot", "dog"], optimalSteps: 3, score: 150, dailyChallenge: challenge)

        XCTAssertEqual(chain.shareText, """
            Word Chains Daily Challenge · 2023-11-14 · Easy
            3 moves · 150 points

            ⬜🟩⬜
            ⬜⬜🟩
            🟩⬜⬜
            """)
        XCTAssertEqual(samePositions.shareText, chain.shareText)
        XCTAssertNotEqual(differentPositions.shareText, chain.shareText)
    }

    func testCompletionIsSpecificToTheStartDateAndDifficulty() throws {
        let defaults = isolatedDefaults()
        let playing = makeGame(defaults: defaults)
        let tomorrow = today.addingTimeInterval(86_400)
        XCTAssertTrue(playing.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
        let firstChain = try solve(playing)
        XCTAssertNil(playing.dailyResult(difficulty: .medium, date: today, calendar: utc))
        XCTAssertNil(playing.dailyResult(difficulty: .easy, date: tomorrow, calendar: utc))

        XCTAssertTrue(playing.startNewGame(mode: .dailyChallenge, difficulty: .medium, date: today, calendar: utc))
        let secondChain = try solve(playing)
        XCTAssertTrue(playing.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: tomorrow, calendar: utc))
        let nextChain = try solve(playing)

        let relaunched = makeGame(defaults: defaults)
        XCTAssertEqual(relaunched.dailyResult(difficulty: .easy, date: today, calendar: utc)?.chain, firstChain)
        XCTAssertEqual(relaunched.dailyResult(difficulty: .medium, date: today, calendar: utc)?.chain, secondChain)
        XCTAssertEqual(relaunched.dailyResult(difficulty: .easy, date: tomorrow, calendar: utc)?.chain, nextChain)
        XCTAssertEqual(relaunched.puzzlesSolved, 3)
    }

    func testAnUnfinishedDailyCanStillBePlayedAfterRelaunch() {
        let defaults = isolatedDefaults()
        let playing = makeGame(defaults: defaults)
        XCTAssertTrue(playing.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
        XCTAssertEqual(playing.submitWord("xxx"), .notInDictionary)

        let relaunched = makeGame(defaults: defaults)
        XCTAssertNil(relaunched.dailyResult(difficulty: .easy, date: today, calendar: utc))
        XCTAssertTrue(relaunched.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
        XCTAssertEqual(relaunched.totalScore, 0)
    }

    /// The first move of the day's Easy daily, played and left unsolved.
    private func playFirstMove(_ game: GameState, date: Date? = nil) throws -> [String] {
        XCTAssertTrue(game.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: date ?? today, calendar: utc))
        let puzzle = try XCTUnwrap(game.currentPuzzle)
        let path = try XCTUnwrap(game.graph?.shortestPath(from: puzzle.start, to: puzzle.target))
        XCTAssertEqual(game.submitWord(path[1]), .valid)
        return Array(path.prefix(2))
    }

    func testAnUnfinishedDailyResumesItsChainAfterRelaunch() throws {
        let defaults = isolatedDefaults()
        let played = try playFirstMove(makeGame(defaults: defaults))

        let relaunched = makeGame(defaults: defaults)
        XCTAssertTrue(relaunched.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
        XCTAssertEqual(relaunched.chain, played)
        XCTAssertFalse(relaunched.isComplete)
    }

    func testAnUnfinishedDailyResumesAfterAnotherModeIsPlayed() throws {
        let game = makeGame(defaults: isolatedDefaults())
        let played = try playFirstMove(game)
        XCTAssertTrue(game.startNewGame(mode: .quickPlay, difficulty: .easy))

        XCTAssertTrue(game.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
        XCTAssertEqual(game.chain, played)
    }

    func testAnUndoneWordIsNotResumed() throws {
        let defaults = isolatedDefaults()
        let playing = makeGame(defaults: defaults)
        let played = try playFirstMove(playing)
        playing.undo()

        let relaunched = makeGame(defaults: defaults)
        XCTAssertTrue(relaunched.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
        XCTAssertEqual(relaunched.chain, [played[0]])
        XCTAssertFalse(relaunched.dailyInProgress(difficulty: .easy, date: today, calendar: utc))
    }

    func testEachDifficultyKeepsItsOwnProgress() throws {
        let game = makeGame(defaults: isolatedDefaults())
        let easy = try playFirstMove(game)
        XCTAssertTrue(game.startNewGame(mode: .dailyChallenge, difficulty: .medium, date: today, calendar: utc))
        let puzzle = try XCTUnwrap(game.currentPuzzle)
        let path = try XCTUnwrap(game.graph?.shortestPath(from: puzzle.start, to: puzzle.target))
        XCTAssertEqual(game.submitWord(path[1]), .valid)

        XCTAssertTrue(game.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
        XCTAssertEqual(game.chain, easy)
        XCTAssertTrue(game.startNewGame(mode: .dailyChallenge, difficulty: .medium, date: today, calendar: utc))
        XCTAssertEqual(game.chain, Array(path.prefix(2)))
    }

    func testResumingFinishesTheDailyForTheDayItWasStarted() throws {
        let defaults = isolatedDefaults()
        _ = try playFirstMove(makeGame(defaults: defaults))

        let relaunched = makeGame(defaults: defaults)
        XCTAssertTrue(relaunched.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
        XCTAssertEqual(relaunched.chain.count, 2)
        let puzzle = try XCTUnwrap(relaunched.currentPuzzle)
        let rest = try XCTUnwrap(relaunched.graph?.shortestPath(from: relaunched.chain.last!, to: puzzle.target))
        for word in rest.dropFirst() { _ = relaunched.submitWord(word) }
        XCTAssertTrue(relaunched.isComplete)
        XCTAssertEqual(relaunched.score, 150, "a resumed optimal chain still scores as optimal")

        let again = makeGame(defaults: defaults)
        XCTAssertEqual(again.dailyResult(difficulty: .easy, date: today, calendar: utc)?.score, 150)
        XCTAssertFalse(again.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
    }

    func testAPastDaysProgressIsNotResumed() throws {
        let defaults = isolatedDefaults()
        let played = try playFirstMove(makeGame(defaults: defaults))
        _ = try playFirstMove(makeGame(defaults: defaults), date: today.addingTimeInterval(86_400))

        let relaunched = makeGame(defaults: defaults)
        XCTAssertTrue(relaunched.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
        XCTAssertEqual(relaunched.chain, [played[0]], "a move in a later day's daily drops earlier progress")
    }

    func testProgressOnAPuzzleTheDayNoLongerDealsIsDropped() throws {
        let defaults = isolatedDefaults()
        let played = try playFirstMove(makeGame(defaults: defaults))

        let updated = makeGame(defaults: defaults, words: ["pin", "pan", "man", "map"])
        XCTAssertTrue(updated.dailyInProgress(difficulty: .easy, date: today, calendar: utc))
        XCTAssertTrue(updated.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
        let puzzle = try XCTUnwrap(updated.currentPuzzle)
        XCTAssertNotEqual(puzzle.start, played[0])
        XCTAssertEqual(updated.chain, [puzzle.start])
        XCTAssertFalse(updated.dailyInProgress(difficulty: .easy, date: today, calendar: utc))
    }

    func testOnlyALegalUnfinishedLadderIsResumed() {
        let graph = makeGame(defaults: isolatedDefaults()).graph!
        let puzzle = Puzzle(start: "cat", target: "dog", optimalLength: 4, difficulty: .easy)
        XCTAssertTrue(GameState.canResume(["cat", "cot", "cog"], on: puzzle, in: graph))
        XCTAssertFalse(GameState.canResume(["cot", "cog"], on: puzzle, in: graph), "another start")
        XCTAssertFalse(GameState.canResume(["cat", "cut"], on: puzzle, in: graph), "a word the list lacks")
        XCTAssertFalse(GameState.canResume(["cat", "cog"], on: puzzle, in: graph), "two letters changed")
        XCTAssertFalse(GameState.canResume(["cat", "cot", "cog", "dog"], on: puzzle, in: graph), "already solved")
        let otherTarget = Puzzle(start: "cat", target: "cot", optimalLength: 2, difficulty: .easy)
        XCTAssertFalse(GameState.canResume(["cat", "cot", "cog"], on: otherTarget, in: graph), "holds the new target")
    }

    func testQuickPlayIsNotResumed() throws {
        let defaults = isolatedDefaults()
        let playing = makeGame(defaults: defaults)
        XCTAssertTrue(playing.startNewGame(mode: .quickPlay, difficulty: .easy))
        let puzzle = try XCTUnwrap(playing.currentPuzzle)
        let path = try XCTUnwrap(playing.graph?.shortestPath(from: puzzle.start, to: puzzle.target))
        XCTAssertEqual(playing.submitWord(path[1]), .valid)

        let relaunched = makeGame(defaults: defaults)
        XCTAssertTrue(relaunched.startNewGame(mode: .quickPlay, difficulty: .easy))
        XCTAssertEqual(relaunched.chain.count, 1)
    }

    func testADailyOpenPastMidnightSaysItStillCountsForItsDay() throws {
        // West of GMT, so the note can't read the day in the device's zone.
        let deviceZone = NSTimeZone.default
        NSTimeZone.default = TimeZone(identifier: "America/Los_Angeles")!
        addTeardownBlock { NSTimeZone.default = deviceZone }
        let game = makeGame(defaults: isolatedDefaults())
        let english = Locale(identifier: "en_US")
        _ = try playFirstMove(game)
        XCTAssertNil(game.dayChangeNote(now: today, calendar: utc, locale: english))

        let tomorrow = today.addingTimeInterval(86_400)
        XCTAssertEqual(game.dayChangeNote(now: tomorrow, calendar: utc, locale: english),
                       "A new Daily is ready. Finish this one here to count it for Nov 14.")
        let puzzle = try XCTUnwrap(game.currentPuzzle)
        let rest = try XCTUnwrap(game.graph?.shortestPath(from: game.chain.last!, to: puzzle.target))
        for word in rest.dropFirst() { _ = game.submitWord(word) }
        XCTAssertTrue(game.isComplete)
        XCTAssertNil(game.dayChangeNote(now: tomorrow, calendar: utc, locale: english))
        XCTAssertNotNil(game.dailyResult(difficulty: .easy, date: today, calendar: utc))
        XCTAssertNil(game.dailyResult(difficulty: .easy, date: tomorrow, calendar: utc))
    }

    func testOnlyAPlayedUnsolvedDailyIsInProgress() throws {
        let game = makeGame(defaults: isolatedDefaults())
        XCTAssertTrue(game.startNewGame(mode: .dailyChallenge, difficulty: .easy, date: today, calendar: utc))
        XCTAssertFalse(game.dailyInProgress(difficulty: .easy, date: today, calendar: utc))
        let puzzle = try XCTUnwrap(game.currentPuzzle)
        let path = try XCTUnwrap(game.graph?.shortestPath(from: puzzle.start, to: puzzle.target))
        XCTAssertEqual(game.submitWord(path[1]), .valid)
        XCTAssertTrue(game.dailyInProgress(difficulty: .easy, date: today, calendar: utc))
        XCTAssertFalse(game.dailyInProgress(difficulty: .medium, date: today, calendar: utc))
        for word in path.dropFirst(2) { _ = game.submitWord(word) }
        XCTAssertFalse(game.dailyInProgress(difficulty: .easy, date: today, calendar: utc))
    }

    func testStorageDateUsesTheSameLocalDayAsTheDailyPuzzle() {
        var pacific = utc
        pacific.timeZone = TimeZone(identifier: "America/Los_Angeles")!
        let shortlyAfterMidnightUTC = Date(timeIntervalSince1970: 1_700_008_000)
        XCTAssertEqual(DailyChallenge(date: shortlyAfterMidnightUTC, difficulty: .medium, calendar: utc).day, "2023-11-15")
        XCTAssertEqual(DailyChallenge(date: shortlyAfterMidnightUTC, difficulty: .medium, calendar: pacific).day, "2023-11-14")
    }

    private func ladder(_ words: [String]) -> WordGraph {
        WordGraph(nodes: words, edges: words.map { word in
            words.indices.filter { GameState.isOneLetterAway(word, words[$0]) }
        })
    }

    func testASuboptimalDailyOffersTheShortestChain() {
        let graph = ladder(["cat", "cot", "cog", "dog", "bat", "bot", "bog"])
        let challenge = DailyChallenge(date: today, difficulty: .easy, calendar: utc)
        let long = PuzzleResult(chain: ["cat", "bat", "bot", "bog", "dog"], optimalSteps: 3, score: 140, dailyChallenge: challenge)
        XCTAssertEqual(long.bestPath(in: graph), ["cat", "cot", "cog", "dog"])
    }

    func testAnOptimalDailyOffersNoBestPath() {
        let graph = ladder(["cat", "cot", "cog", "dog", "bat", "bot", "bog"])
        let challenge = DailyChallenge(date: today, difficulty: .easy, calendar: utc)
        let best = PuzzleResult(chain: ["cat", "cot", "cog", "dog"], optimalSteps: 3, score: 150, dailyChallenge: challenge)
        XCTAssertNil(best.bestPath(in: graph))
    }

    func testOnlyTheDailyOffersABestPath() {
        let graph = ladder(["cat", "cot", "cog", "dog", "bat", "bot", "bog"])
        let quickPlay = PuzzleResult(chain: ["cat", "bat", "bot", "bog", "dog"], optimalSteps: 3, score: 140, dailyChallenge: nil)
        XCTAssertNil(quickPlay.bestPath(in: graph))
    }
}
