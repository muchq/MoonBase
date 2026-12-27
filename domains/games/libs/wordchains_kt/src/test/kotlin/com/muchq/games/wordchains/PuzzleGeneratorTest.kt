package com.muchq.games.wordchains

import com.muchq.games.wordchains.Difficulty.EASY
import com.muchq.games.wordchains.Difficulty.MEDIUM
import java.time.LocalDate
import kotlin.random.Random
import org.assertj.core.api.Assertions.assertThat
import org.junit.jupiter.api.Test

class PuzzleGeneratorTest {
    private val day = DailyChallenge(LocalDate.parse("2026-12-07"), EASY)

    @Test
    fun `optimal steps counts moves, not words`() {
        assertThat(Puzzle("newt", "pint", optimalLength = 5, MEDIUM).optimalSteps).isEqualTo(4)
    }

    @Test
    fun `puzzles start and end on puzzle words`() {
        val ends = setOf("cat", "dog", "hat", "zzz")
        val generator = PuzzleGenerator(RING, ends, Random(1))
        val puzzles = List(50) { generator.randomPuzzle(EASY)!! } + generator.dailyPuzzle(day)!!
        assertThat(puzzles.flatMap { listOf(it.start, it.target) }.toSet())
            .containsExactlyInAnyOrder("cat", "dog", "hat")
    }

    @Test
    fun `without a list any graph word may be an end`() {
        val generator = PuzzleGenerator(RING, random = Random(1))
        val ends = List(200) { generator.randomPuzzle(EASY)!! }.flatMap { listOf(it.start, it.target) }
        assertThat(ends.toSet()).containsExactlyInAnyOrderElementsOf(RING.words)
    }

    @Test
    fun `random puzzles are three to eight words long while any are`() {
        val generator = PuzzleGenerator(RING, random = Random(1))
        repeat(200) {
            val puzzle = generator.randomPuzzle(EASY)!!
            assertThat(puzzle.optimalLength).isBetween(3, 8)
            assertThat(RING.shortestPath(puzzle.start, puzzle.target)).hasSize(puzzle.optimalLength)
        }
    }

    // cat → cot is two words: only the fallback accepts it.
    @Test
    fun `with no such pair any connected pair will do`() {
        val generator = PuzzleGenerator(WordGraph(listOf("cat", "cot")), random = Random(1))
        assertThat(generator.randomPuzzle(EASY)!!.optimalLength).isEqualTo(2)
        assertThat(generator.dailyPuzzle(day)!!.optimalLength).isEqualTo(2)
    }

    @Test
    fun `there is no puzzle without a connected pair of the length`() {
        val generator = PuzzleGenerator(WordGraph(listOf("cat", "dog", "cold")), random = Random(1))
        for (difficulty in Difficulty.entries) {
            assertThat(generator.randomPuzzle(difficulty)).isNull()
            assertThat(generator.dailyPuzzle(DailyChallenge(day.day, difficulty))).isNull()
        }
    }
}
