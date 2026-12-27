package com.muchq.games.wordchains

import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import org.assertj.core.api.Assertions.assertThat
import org.junit.jupiter.api.Test

/** The daily puzzles iOS and wordchains.uk/play deal; game.test.mjs reads the same files. */
class DailyPuzzleTest {
    @Test
    fun `the daily is the one iOS and the web deal for the player's local day`() {
        val generator = PuzzleGenerator(RING)
        val vectors = rows("DAILY_VECTORS")
        assertThat(vectors).isNotEmpty()
        for ((at, zone, day, start, target) in vectors) {
            val daily = DailyChallenge.on(
                Instant.ofEpochSecond(at.toLong()), ZoneId.of(zone), Difficulty.EASY,
            )
            assertThat(daily.storageKey).isEqualTo("$day.3")
            val puzzle = generator.dailyPuzzle(daily)!!
            assertThat(listOf(puzzle.start, puzzle.target)).`as`("%s %s", at, zone).containsExactly(start, target)
        }
    }

    @Test
    fun `the shipped word lists deal the web's daily at every difficulty`() {
        val generator = PuzzleGenerator(
            WordGraph(parseWords(fixture("RACE_WORDS"))), parseWords(fixture("COMMON_WORDS")),
        )
        val dealt = rows("DAILY_PUZZLES").map { (day, letters, start, target, length) ->
            val difficulty = Difficulty.entries.single { it.letterCount == letters.toInt() }
            assertThat(generator.dailyPuzzle(DailyChallenge(LocalDate.parse(day), difficulty)))
                .isEqualTo(Puzzle(start, target, length.toInt(), difficulty))
            difficulty
        }
        assertThat(dealt).containsAll(Difficulty.entries)
    }

    // The pair is too close for all but the last tries, so which way round it
    // comes depends on how many came before.
    @Test
    fun `the fallback deals the web's daily`() {
        val generator = PuzzleGenerator(WordGraph(listOf("cat", "cot")))
        val vectors = rows("DAILY_FALLBACKS")
        assertThat(vectors).isNotEmpty()
        for ((day, start, target) in vectors) {
            assertThat(generator.dailyPuzzle(DailyChallenge(LocalDate.parse(day), Difficulty.EASY)))
                .isEqualTo(Puzzle(start, target, optimalLength = 2, Difficulty.EASY))
        }
    }
}
