package com.muchq.games.wordchains

import kotlin.random.Random

/** Deals puzzles between [ends], the puzzle words; null, between any words in the graph. */
class PuzzleGenerator(
    private val graph: WordGraph,
    ends: Set<String>? = null,
    private val random: Random = Random.Default,
) {
    private val candidates: Map<Int, List<String>> =
        graph.words.filter { ends == null || it in ends }.groupBy { it.length }

    fun randomPuzzle(difficulty: Difficulty): Puzzle? =
        deal(difficulty, pickyTries = 100, anyTries = 50) { random.nextInt(it) }

    /**
     * The puzzle iOS and wordchains.uk/play deal for the same day: the seed,
     * its 64-bit wraparound and the number of tries all have to match theirs.
     */
    fun dailyPuzzle(challenge: DailyChallenge): Puzzle? {
        val difficulty = challenge.difficulty
        var seed = challenge.day.toEpochDay() * 2654435761 + difficulty.letterCount * 7919
        return deal(difficulty, pickyTries = 200, anyTries = 50) { count ->
            seed = seed * 6364136223846793005 + 1442695040888963407
            (seed ushr 33).toInt() % count
        }
    }

    /** Tries for a chain of 3 to 8 words, then for any connected pair. */
    private fun deal(difficulty: Difficulty, pickyTries: Int, anyTries: Int, pick: (Int) -> Int): Puzzle? {
        val words = candidates[difficulty.letterCount].orEmpty()
        if (words.size < 2) return null
        repeat(pickyTries + anyTries) { attempt ->
            val start = words[pick(words.size)]
            val target = words[pick(words.size)]
            if (start == target) return@repeat
            val length = graph.shortestPath(start, target)?.size ?: return@repeat
            if (attempt >= pickyTries || length in 3..8) return Puzzle(start, target, length, difficulty)
        }
        return null
    }
}
