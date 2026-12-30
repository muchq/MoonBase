package com.muchq.games.wordchains

import com.muchq.games.wordchains.Difficulty.EASY
import com.muchq.games.wordchains.Difficulty.MEDIUM
import com.muchq.games.wordchains.InputResult.ALREADY_USED
import com.muchq.games.wordchains.InputResult.GAME_COMPLETE
import com.muchq.games.wordchains.InputResult.NOT_IN_DICTIONARY
import com.muchq.games.wordchains.InputResult.NOT_ONE_LETTER_AWAY
import com.muchq.games.wordchains.InputResult.NO_ROUTE
import com.muchq.games.wordchains.InputResult.REACHED_TARGET
import com.muchq.games.wordchains.InputResult.VALID
import com.muchq.games.wordchains.InputResult.WRONG_LENGTH
import java.time.LocalDate
import kotlin.time.Duration
import org.assertj.core.api.Assertions.assertThat
import org.junit.jupiter.api.Test

class GameTest {
    // cot and cab hang off cat; cab leads nowhere else.
    private val graph = WordGraph(listOf("cat", "cot", "cog", "dog", "dat", "dot", "cab"))
    private val daily = DailyChallenge(LocalDate.parse("2026-12-07"), EASY)

    private fun game(stats: SoloStats = SoloStats()) =
        Game(PuzzleGenerator(graph, setOf("cat", "dog"), CatToDog()), stats) { Duration.ZERO }

    private fun quickPlay() = game().also { assertThat(it.startQuickPlay(EASY)).isTrue() }

    private val Game.now get() = state!!

    @Test
    fun `nothing happens before a game starts`() {
        val game = game()
        assertThat(game.submit("cot")).isNull()
        assertThat(game.hint()).isNull()
        assertThat(game.skip()).isFalse()
        game.undo()
        game.tick()
        game.clearFeedback()
        assertThat(game.state).isNull()
    }

    @Test
    fun `a game starts on its puzzle's first word`() {
        assertThat(quickPlay().state).isEqualTo(GameState(Puzzle("cat", "dog", 4, EASY)))
    }

    @Test
    fun `a game that cannot be dealt leaves the one in play`() {
        val game = quickPlay()
        val before = game.state
        assertThat(game.startQuickPlay(MEDIUM)).isFalse()
        assertThat(game.startTimeAttack(MEDIUM)).isFalse()
        assertThat(game.startDaily(daily.copy(difficulty = MEDIUM))).isFalse()
        assertThat(game.state).isEqualTo(before)
    }

    @Test
    fun `a bad word is refused and says why`() {
        val game = quickPlay()
        for ((word, result, feedback) in listOf(
            Triple("zz", WRONG_LENGTH, "Must be 3 letters"),
            Triple("cat", ALREADY_USED, "Already in the chain"),
            Triple("zzz", NOT_IN_DICTIONARY, "Not in dictionary"),
            Triple("cog", NOT_ONE_LETTER_AWAY, "Change exactly one letter"),
        )) {
            assertThat(game.submit(word)).isEqualTo(result)
            assertThat(game.now.lastResult).isEqualTo(result)
            assertThat(game.now.feedback).isEqualTo(feedback)
            assertThat(game.now.chain).containsExactly("cat")
        }
        game.clearFeedback()
        assertThat(game.now.feedback).isEmpty()
    }

    @Test
    fun `no word is used twice, however far back`() {
        val game = quickPlay()
        listOf("dat", "dot", "cot").forEach(game::submit)
        assertThat(game.submit("cat")).isEqualTo(ALREADY_USED)
        assertThat(game.submit("dat")).isEqualTo(ALREADY_USED)
        assertThat(game.now.chain).containsExactly("cat", "dat", "dot", "cot")
    }

    @Test
    fun `a good word joins the chain, whatever its case and spacing`() {
        val game = quickPlay()
        game.submit("zzz")
        assertThat(game.submit(" COT ")).isEqualTo(VALID)
        assertThat(game.now.chain).containsExactly("cat", "cot")
        assertThat(game.now.feedback).isEmpty()
        assertThat(game.now.result).isNull()
        assertThat(game.stats).isEqualTo(SoloStats())
    }

    @Test
    fun `reaching the target completes the puzzle and records it`() {
        val game = quickPlay()
        assertThat(game.now.isComplete).isFalse()
        game.solve()
        assertThat(game.now.isComplete).isTrue()
        assertThat(game.now.result).isEqualTo(PuzzleResult(listOf("cat", "cot", "cog", "dog"), 3, 150))
        assertThat(game.stats).isEqualTo(
            SoloStats(puzzlesSolved = 1, optimalSolves = 1, bestStreak = 1, totalScore = 150),
        )
    }

    @Test
    fun `a longer chain scores less`() {
        val game = quickPlay()
        listOf("dat", "dot", "cot", "cog", "dog").forEach(game::submit)
        assertThat(game.now.result!!.score).isEqualTo(80)
        assertThat(game.stats.optimalSolves).isZero()
    }

    @Test
    fun `a complete puzzle takes no more words, undos or hints`() {
        val game = quickPlay().also { it.solve() }
        val before = game.state
        assertThat(game.submit("dot")).isEqualTo(GAME_COMPLETE)
        assertThat(game.now.canUndo).isFalse()
        game.undo()
        assertThat(game.hint()).isNull()
        assertThat(game.state).isEqualTo(before)
        assertThat(game.stats.puzzlesSolved).isEqualTo(1)
    }

    @Test
    fun `the streak counts solves since launch and its best outlives them`() {
        val game = game(SoloStats(bestStreak = 1))
        repeat(2) {
            game.startQuickPlay(EASY)
            game.solve()
        }
        assertThat(game.stats.bestStreak).isEqualTo(2)
        val relaunched = game(game.stats)
        relaunched.startQuickPlay(EASY)
        relaunched.solve()
        assertThat(relaunched.stats.bestStreak).isEqualTo(2)
    }

    @Test
    fun `undo takes back a word for free, but never the first`() {
        val game = quickPlay()
        assertThat(game.now.canUndo).isFalse()
        game.undo()
        assertThat(game.now.chain).containsExactly("cat")

        game.submit("dat")
        game.submit("zzz")
        game.undo()
        assertThat(game.now.chain).containsExactly("cat")
        assertThat(game.now.feedback).isEmpty()
        game.solve()
        assertThat(game.now.result!!.score).isEqualTo(150)
    }

    @Test
    fun `a hint is the next word on a shortest path from here`() {
        val game = quickPlay()
        game.submit("zzz")
        assertThat(game.hint()).isEqualTo("cot")
        assertThat(game.now.chain).containsExactly("cat")
        assertThat(game.now.feedback).isEmpty()
        game.submit("dat")
        assertThat(game.hint()).isEqualTo("dot")
    }

    @Test
    fun `a dead end has no hint and says to undo`() {
        val game = quickPlay()
        game.submit("cab")
        assertThat(game.hint()).isNull()
        assertThat(game.now.lastResult).isEqualTo(NO_ROUTE)
        assertThat(game.now.feedback).isEqualTo("No unused route. Undo to try another path.")
    }

    @Test
    fun `the daily has no hints and no skips`() {
        val game = game()
        assertThat(game.startDaily(daily)).isTrue()
        val before = game.state
        assertThat(game.now.hintsAllowed).isFalse()
        assertThat(game.hint()).isNull()
        assertThat(game.now.canSkip).isFalse()
        assertThat(game.skip()).isFalse()
        assertThat(game.state).isEqualTo(before)
    }

    @Test
    fun `a solved daily is kept and cannot be replayed after a relaunch`() {
        val game = game()
        game.startDaily(daily)
        game.solve()
        assertThat(game.stats.dailyResults).isEqualTo(mapOf(daily to game.now.result))
        assertThat(game.now.result!!.daily).isEqualTo(daily)

        val relaunched = game(game.stats)
        assertThat(relaunched.startDaily(daily)).isFalse()
        assertThat(relaunched.state).isNull()
        assertThat(relaunched.startDaily(daily.copy(day = daily.day.plusDays(1)))).isTrue()
    }

    @Test
    fun `solving one difficulty's daily leaves the day's others`() {
        val game = Game(PuzzleGenerator(WordGraph(listOf("cat", "cot", "cog", "cold", "cord", "card")))) { Duration.ZERO }
        assertThat(game.startDaily(daily)).isTrue()
        game.solve()
        assertThat(game.startDaily(daily)).isFalse()
        assertThat(game.startDaily(daily.copy(difficulty = MEDIUM))).isTrue()
    }

    @Test
    fun `an unfinished daily can be started again`() {
        val game = game()
        game.startDaily(daily)
        game.submit("cot")
        assertThat(game(game.stats).startDaily(daily)).isTrue()
    }
}
