import XCTest
@testable import WordChains

// The race said the same way as on the web table (muchq.github.io
// src/apps/wordchains/race.ts): a step is a word played after the start.
final class RaceTextTests: XCTestCase {

    // The hub's par counts both ends of a shortest ladder.
    func testParIsSaidInSteps() {
        XCTAssertEqual(RaceText.parSteps(5), 4)
        XCTAssertEqual(RaceText.steps(1), "1 step")
        XCTAssertEqual(RaceText.steps(4), "4 steps")
    }

    // MARK: - How a race ended

    private func race(_ runners: [WordchainRunner], firstFinishWins: Bool? = true) -> WordchainView {
        var view = WordchainView(gameId: "W1", phase: .over, start: "cold", target: "warm", par: 5, startedAtMs: 1_000,
                                 deadlineMs: 181_000, runners: runners, result: nil)
        view.firstFinishWins = firstFinishWins
        return view
    }

    private func seat(_ id: String, _ words: Int, finishedAtMs: Int64? = nil, left: Bool = false, sittingOut: Bool? = nil) -> WordchainRunner {
        var runner = WordchainRunner(playerId: id, words: words, finishedAtMs: finishedAtMs, left: left, ladder: nil, wins: 0)
        runner.sittingOut = sittingOut
        return runner
    }

    private func said(_ ending: WordchainEnding, _ winners: [String], to viewer: String, in race: WordchainView) -> String {
        RaceText.result(WordchainResult(ending: ending, winners: winners), race: race, viewer: viewer)
    }

    func testTheFirstToFinishIsSaidFromEachSide() {
        let ended = race([seat("alice", 5, finishedAtMs: 43_000), seat("bob", 1)])
        XCTAssertEqual(said(.finished, ["alice"], to: "alice", in: ended), "You got to WARM first, in 5 steps.")
        XCTAssertEqual(said(.finished, ["alice"], to: "bob", in: ended), "alice got to WARM first, in 5 steps. You were on step 1.")
        XCTAssertEqual(said(.finished, ["alice"], to: "cat", in: ended), "alice got to WARM first, in 5 steps.")
        let still = race([seat("alice", 5, finishedAtMs: 43_000), seat("bob", 0)])
        XCTAssertEqual(said(.finished, ["alice"], to: "bob", in: still), "alice got to WARM first, in 5 steps. You hadn’t started.")
    }

    // Fewest steps wins there, so "first" would be wrong; nor is it known
    // from a hub that doesn't say.
    func testARaceOnStepsSaysWhoWonNotWhoWasFirst() {
        for rule in [false, nil] {
            let ended = race([seat("alice", 4, finishedAtMs: 9_000), seat("bob", 4, finishedAtMs: 9_000)], firstFinishWins: rule)
            XCTAssertEqual(said(.finished, ["bob"], to: "alice", in: ended), "bob won, in 4 steps.")
            XCTAssertEqual(said(.finished, ["alice", "bob"], to: "alice", in: ended), "You and bob share the win, in 4 steps.")
        }
    }

    func testTimeRunningOutSaysWhoWonOrThatNobodyDid() {
        let ended = race([seat("alice", 4, finishedAtMs: 9_000), seat("bob", 2)], firstFinishWins: false)
        XCTAssertEqual(said(.timeout, ["alice"], to: "bob", in: ended), "Time ran out. alice won, in 4 steps.")
        XCTAssertEqual(said(.timeout, [], to: "bob", in: ended), "Time ran out. Nobody got to WARM.")
    }

    func testAPlayerLeavingIsNamed() {
        let ended = race([seat("alice", 2), seat("bob", 1, left: true)])
        XCTAssertEqual(said(.leave, [], to: "alice", in: ended), "bob left. Nobody got to WARM.")
        let won = race([seat("alice", 4, finishedAtMs: 9_000), seat("bob", 1, left: true)], firstFinishWins: false)
        XCTAssertEqual(said(.leave, ["alice"], to: "alice", in: won), "bob left. You won, in 4 steps.")
    }

    // An id is as its player chose it, even one that starts like "you".
    func testOnlyTheViewerIsYou() {
        let ended = race([seat("youngsam", 3, finishedAtMs: 9_000)], firstFinishWins: false)
        XCTAssertEqual(said(.finished, ["youngsam"], to: "alice", in: ended), "youngsam won, in 3 steps.")
    }

    // A winner the view no longer lists still wins; only the count is unsaid.
    func testAWinnerMissingFromTheRunnersIsNamedWithoutACount() {
        XCTAssertEqual(said(.finished, ["dan"], to: "alice", in: race([], firstFinishWins: false)), "dan won.")
    }

    func testTheRuleIsSaidOnceTheHubSaysIt() {
        XCTAssertEqual(RaceText.rule(firstFinishWins: true), "First to finish wins.")
        XCTAssertEqual(RaceText.rule(firstFinishWins: false), "Fewest steps wins. Ties go to the faster finish.")
        XCTAssertNil(RaceText.rule(firstFinishWins: nil))
    }

    func testEachRunnersLineGivesTheirTimeAndStepsAgainstPar() {
        let ended = race([])
        XCTAssertEqual(RaceText.outcome(seat("a", 4, finishedAtMs: 43_000), in: ended), "Finished in 0:42 · 4 steps, on par")
        XCTAssertEqual(RaceText.outcome(seat("a", 6, finishedAtMs: 66_400), in: ended), "Finished in 1:05 · 6 steps, 2 over par")
        XCTAssertEqual(RaceText.outcome(seat("a", 1), in: ended), "Didn’t finish · 1 step")
        XCTAssertEqual(RaceText.outcome(seat("a", 1, left: true), in: ended), "Left · 1 step")
        XCTAssertEqual(RaceText.outcome(seat("a", 4, finishedAtMs: 43_000, left: true), in: ended), "Finished in 0:42 · 4 steps, on par · left")
        XCTAssertEqual(RaceText.outcome(seat("a", 0, sittingOut: true), in: ended), "Sat this one out")
    }

    // Another host's clock can stamp a finish before the start.
    func testAFinishTimeIsNeverNegative() {
        XCTAssertEqual(RaceText.outcome(seat("a", 4, finishedAtMs: 500), in: race([])), "Finished in 0:00 · 4 steps, on par")
    }

    // The running score, not this race's result.
    func testWinsAreTheTablesScoreSoFar() {
        XCTAssertEqual(RaceText.score(wins: 1), "1 win so far")
        XCTAssertEqual(RaceText.score(wins: 0), "0 wins so far")
    }

    // MARK: - Practice

    // A lone seat practicing has no one to beat: the result is how it went
    // against par, never a win, whatever the hub's result lists.
    func testAPracticeRaceIsSaidAgainstParNotAsAWin() {
        let finished = [WordchainRunner(playerId: "alice", words: 5, finishedAtMs: 1, left: false, ladder: nil, wins: 0)]
        let stuck = [WordchainRunner(playerId: "alice", words: 2, finishedAtMs: nil, left: false, ladder: nil, wins: 0)]
        XCTAssertEqual(RaceText.practice(WordchainResult(ending: .finished, winners: ["alice"]), runners: finished, viewer: "alice", par: 5),
                       "You finished in 5 steps; par is 4.")
        XCTAssertEqual(RaceText.practice(WordchainResult(ending: .finished, winners: ["alice"]), runners: finished, viewer: "alice", par: 6),
                       "You finished in 5 steps: on par.")
        XCTAssertEqual(RaceText.practice(WordchainResult(ending: .timeout, winners: []), runners: stuck, viewer: "alice", par: 5),
                       "Time ran out.")
    }

    func testTheClockReadsMinutesAndSecondsAndStopsAtZero() {
        XCTAssertEqual(RaceText.clock(msLeft: 180_000), "3:00")
        XCTAssertEqual(RaceText.clock(msLeft: 61_001), "1:02")
        XCTAssertEqual(RaceText.clock(msLeft: 999), "0:01")
        XCTAssertEqual(RaceText.clock(msLeft: -5), "0:00")
    }
}
