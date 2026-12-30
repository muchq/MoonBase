package com.muchq.games.wordchains

import com.muchq.games.wordchains.Difficulty.EASY
import com.muchq.games.wordchains.Difficulty.HARD
import com.muchq.games.wordchains.Difficulty.MEDIUM
import java.time.LocalDate
import org.assertj.core.api.Assertions.assertThat
import org.junit.jupiter.api.Test

class ResultsTest {
    private val daily = DailyChallenge(LocalDate.parse("2023-11-14"), EASY)
    private val graph = WordGraph(listOf("cat", "cot", "cog", "dog", "bat", "bot", "bog"))
    private val long = PuzzleResult(listOf("cat", "bat", "bot", "bog", "dog"), 3, 90, daily)

    @Test
    fun `scoring rewards an optimal chain and takes ten per extra word, to a floor`() {
        assertThat(scoreFor(4, 4)).isEqualTo(150)
        assertThat(scoreFor(5, 4)).isEqualTo(90)
        assertThat(scoreFor(13, 4)).isEqualTo(10)
        assertThat(scoreFor(30, 4)).isEqualTo(10)
    }

    @Test
    fun `sharing shows which letters changed, not what they are`() {
        val result = PuzzleResult(listOf("cat", "cot", "cog", "dog"), 3, 150, daily)
        assertThat(result.shareText).isEqualTo(
            """
            Word Chains Daily Challenge · 2023-11-14 · Easy
            3 moves · 150 points

            ⬜🟩⬜
            ⬜⬜🟩
            🟩⬜⬜
            """.trimIndent(),
        )
    }

    @Test
    fun `sharing names each difficulty and counts one move`() {
        fun lines(chain: List<String>, difficulty: Difficulty) =
            PuzzleResult(chain, 1, 150, daily.copy(difficulty = difficulty)).shareText!!.lines()
        assertThat(lines(listOf("cold", "cord"), MEDIUM).take(2))
            .containsExactly("Word Chains Daily Challenge · 2023-11-14 · Medium", "1 move · 150 points")
        assertThat(lines(listOf("stare", "store"), HARD).first()).endsWith(" · Hard")
    }

    @Test
    fun `only a daily is shared`() {
        assertThat(long.copy(daily = null).shareText).isNull()
    }

    @Test
    fun `only a daily solved the long way offers a best path`() {
        assertThat(long.bestPath(graph)).containsExactly("cat", "cot", "cog", "dog")
        assertThat(long.copy(daily = null).bestPath(graph)).isNull()
        assertThat(long.copy(chain = listOf("cat", "cot", "cog", "dog")).bestPath(graph)).isNull()
    }

    @Test
    fun `stats add up solves and keep the best streak`() {
        val optimal = PuzzleResult(listOf("cat", "cot"), 1, 150)
        val stats = SoloStats(bestStreak = 2).solved(optimal, streak = 1).solved(long, streak = 3)
        assertThat(stats).isEqualTo(
            SoloStats(
                puzzlesSolved = 2, optimalSolves = 1, bestStreak = 3, totalScore = 240,
                dailyResults = mapOf(daily to long),
            ),
        )
        assertThat(stats.solved(optimal, streak = 1).bestStreak).isEqualTo(3)
    }

    @Test
    fun `best sprints are kept per difficulty`() {
        val stats = SoloStats().sprinted(EASY, 300).sprinted(HARD, 100).sprinted(EASY, 150)
        assertThat(stats.bestSprints).isEqualTo(mapOf(EASY to 300, HARD to 100))
    }

    @Test
    fun `a sprint below zero is no best`() {
        assertThat(SoloStats().sprinted(EASY, -50)).isEqualTo(SoloStats())
    }
}
