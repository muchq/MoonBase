package com.muchq.games.wordchains

import com.muchq.games.wordchains.Difficulty.EASY
import com.muchq.games.wordchains.InputResult.GAME_COMPLETE
import com.muchq.games.wordchains.InputResult.REACHED_TARGET
import com.muchq.games.wordchains.InputResult.SKIPPED
import com.muchq.games.wordchains.InputResult.TIME_UP
import com.muchq.games.wordchains.InputResult.VALID
import kotlin.time.Duration.Companion.seconds
import org.assertj.core.api.Assertions.assertThat
import org.junit.jupiter.api.Test

class TimeAttackTest {
    private val graph = WordGraph(listOf("cat", "cot", "cog", "dog"))
    private val picks = CatToDog()

    /** The clock starts well past zero, as a phone's does. */
    private val start = 5000.seconds
    private var clock = start
    private val game = Game(PuzzleGenerator(graph, setOf("cat", "dog"), picks)) { clock }

    private fun at(seconds: Double) {
        clock = start + seconds.seconds
    }

    private fun tickAt(seconds: Double) {
        at(seconds)
        game.tick()
    }

    private fun sprint() = assertThat(game.startTimeAttack(EASY)).isTrue()

    private val now get() = game.state!!
    private val sprint get() = now.sprint!!

    @Test
    fun `longer words get a longer sprint`() {
        val words = listOf("cat", "cot", "cog", "cold", "cord", "card", "stare", "store", "stone")
        for ((difficulty, seconds) in Difficulty.entries.zip(listOf(120, 150, 210))) {
            val game = Game(PuzzleGenerator(WordGraph(words))) { clock }
            clock = start
            assertThat(game.startTimeAttack(difficulty)).isTrue()
            assertThat(game.state!!.sprint!!.secondsLeft).isEqualTo(seconds)
            clock = start + (seconds - 0.1).seconds
            game.tick()
            assertThat(game.state!!.sprint!!.summary).isNull()
            clock = start + seconds.seconds
            game.tick()
            assertThat(game.state!!.sprint!!.summary).isNotNull()
        }
    }

    // It also counts the time between ticks: a suspended app stops ticking.
    @Test
    fun `the clock reads whole seconds, and zero only at the deadline`() {
        sprint()
        for ((seconds, left) in listOf(0.2 to 120, 1.0 to 119, 30.0 to 90, 119.9 to 1)) {
            tickAt(seconds)
            assertThat(sprint.secondsLeft).isEqualTo(left)
        }
        assertThat(now.isComplete).isFalse()
        tickAt(120.0)
        assertThat(sprint.secondsLeft).isZero()
        assertThat(sprint.summary).isEqualTo(SprintSummary(best = 0, isNewBest = false))
        assertThat(now.feedback).isEqualTo("Time's up")
    }

    @Test
    fun `a tick within a second changes nothing on screen`() {
        sprint()
        val before = game.state
        tickAt(0.5)
        assertThat(game.state).isSameAs(before)
    }

    @Test
    fun `a word at the deadline ends the sprint instead of counting`() {
        sprint()
        listOf("cot", "cog").forEach(game::submit)
        at(120.0)
        assertThat(game.submit("dog")).isEqualTo(TIME_UP)
        assertThat(now.chain).containsExactly("cat", "cot", "cog")
        assertThat(sprint.summary).isNotNull()
        assertThat(sprint.chains).isEmpty()
        assertThat(game.stats).isEqualTo(SoloStats())
    }

    @Test
    fun `a word just before the deadline counts`() {
        sprint()
        listOf("cot", "cog").forEach(game::submit)
        at(119.999)
        assertThat(game.submit("dog")).isEqualTo(REACHED_TARGET)
        tickAt(120.0)
        assertThat(sprint.summary).isEqualTo(SprintSummary(best = 150, isNewBest = true))
    }

    @Test
    fun `nothing moves once time is up`() {
        sprint()
        game.submit("cot")
        tickAt(120.0)
        game.clearFeedback()
        assertThat(now.feedback).isEqualTo("Time's up")
        val before = game.state
        assertThat(now.isComplete).isTrue()
        assertThat(now.result).isNull()
        assertThat(game.submit("cog")).isEqualTo(TIME_UP)
        assertThat(now.canUndo).isFalse()
        game.undo()
        assertThat(now.canSkip).isFalse()
        assertThat(game.skip()).isFalse()
        tickAt(121.0)
        assertThat(game.state).isEqualTo(before)
    }

    @Test
    fun `a solve is celebrated, then the next puzzle comes`() {
        sprint()
        at(10.0)
        game.solve()
        assertThat(sprint.chains).containsExactly(listOf("cat", "cot", "cog", "dog"))
        assertThat(sprint.score).isEqualTo(150)
        tickAt(10.7)
        assertThat(now.isComplete).isTrue()
        assertThat(game.submit("cot")).isEqualTo(GAME_COMPLETE)
        assertThat(now.canSkip).isFalse()
        assertThat(game.skip()).isFalse()

        tickAt(10.8)
        assertThat(now.isComplete).isFalse()
        assertThat(now.chain).containsExactly("cat")
        assertThat(now.lastResult).isNull()
        assertThat(sprint.chains).hasSize(1)
        assertThat(sprint.secondsLeft).isEqualTo(110)

        game.solve()
        assertThat(sprint.chains).hasSize(2)
        assertThat(sprint.score).isEqualTo(300)
        assertThat(game.stats.puzzlesSolved).isEqualTo(2)
    }

    @Test
    fun `the deadline beats the next puzzle`() {
        sprint()
        at(119.5)
        game.solve()
        tickAt(121.0)
        assertThat(now.isSolved).isTrue()
        assertThat(sprint.summary).isNotNull()
        assertThat(sprint.chains).hasSize(1)
    }

    @Test
    fun `with no next puzzle the sprint still ends and counts its solves`() {
        sprint()
        game.solve()
        picks.isStuck = true
        tickAt(1.0)
        assertThat(now.isSolved).isTrue()
        tickAt(120.0)
        assertThat(sprint.summary).isNotNull()
        assertThat(sprint.chains).hasSize(1)
    }

    @Test
    fun `a skip costs fifty points, even below zero, and there are two`() {
        sprint()
        game.submit("cot")
        assertThat(game.skip()).isTrue()
        assertThat(now.chain).containsExactly("cat")
        assertThat(now.lastResult).isEqualTo(SKIPPED)
        assertThat(now.feedback).isEqualTo("Skipped, −50 points. 1 skip left")
        assertThat(game.skip()).isTrue()
        assertThat(now.feedback).isEqualTo("Skipped, −50 points. No skips left")

        assertThat(now.canSkip).isFalse()
        assertThat(game.skip()).isFalse()
        assertThat(sprint.score).isEqualTo(-100)
        assertThat(sprint.chains).isEmpty()
        tickAt(120.0)
        assertThat(sprint.summary).isEqualTo(SprintSummary(best = 0, isNewBest = false))
    }

    @Test
    fun `a skip keeps the clock and the solves`() {
        sprint()
        game.solve()
        tickAt(30.0)
        val before = sprint
        assertThat(game.skip()).isTrue()
        assertThat(sprint).isEqualTo(before.copy(score = 100, skips = 1))
        tickAt(120.0)
        assertThat(sprint.summary).isNotNull()
    }

    @Test
    fun `a skip with no next puzzle costs nothing`() {
        sprint()
        picks.isStuck = true
        val before = game.state
        assertThat(now.canSkip).isTrue()
        assertThat(game.skip()).isFalse()
        assertThat(game.state).isEqualTo(before)
    }

    @Test
    fun `a skip at the deadline ends the sprint for free`() {
        sprint()
        at(120.0)
        assertThat(game.skip()).isFalse()
        assertThat(sprint.summary).isNotNull()
        assertThat(sprint.score).isZero()
    }

    @Test
    fun `a sprint has no hints`() {
        sprint()
        assertThat(now.hintsAllowed).isFalse()
        assertThat(game.hint()).isNull()
        assertThat(now.feedback).isEmpty()
    }

    @Test
    fun `undo works in a sprint`() {
        sprint()
        assertThat(game.submit("cot")).isEqualTo(VALID)
        game.undo()
        assertThat(now.chain).containsExactly("cat")
    }

    @Test
    fun `the best is recorded once, and only a higher score replaces it`() {
        sprint()
        game.solve()
        tickAt(120.0)
        tickAt(121.0)
        assertThat(game.stats.bestSprints).isEqualTo(mapOf(EASY to 150))

        sprint()
        game.solve()
        tickAt(300.0)
        assertThat(sprint.summary).isEqualTo(SprintSummary(best = 150, isNewBest = false))

        sprint()
        game.solve()
        tickAt(301.0)
        game.solve()
        tickAt(420.0)
        assertThat(sprint.summary).isEqualTo(SprintSummary(best = 300, isNewBest = true))
        assertThat(game.stats.bestSprints).isEqualTo(mapOf(EASY to 300))
    }

    @Test
    fun `a restart drops the old sprint without recording it`() {
        sprint()
        assertThat(game.skip()).isTrue()
        game.solve()
        at(0.5)
        sprint()
        tickAt(1.0)
        assertThat(sprint).isEqualTo(Sprint(deadline = start + 120.5.seconds, secondsLeft = 120))
        assertThat(game.stats.bestSprints).isEmpty()
        assertThat(game.stats.puzzlesSolved).isEqualTo(1)
    }

    @Test
    fun `other modes have no clock`() {
        game.startQuickPlay(EASY)
        tickAt(500.0)
        assertThat(now.sprint).isNull()
        assertThat(now.isComplete).isFalse()
    }
}
