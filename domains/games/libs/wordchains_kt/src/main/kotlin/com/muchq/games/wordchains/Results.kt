package com.muchq.games.wordchains

/** Base 100, 50 more for an optimal chain, 10 off per extra word, at least 10. */
fun scoreFor(wordsUsed: Int, optimalLength: Int): Int {
    val extra = wordsUsed - optimalLength
    return if (extra == 0) 150 else maxOf(10, 100 - 10 * extra)
}

/** A solved puzzle. [daily] is null for any but the Daily Challenge. */
data class PuzzleResult(
    val chain: List<String>,
    val optimalSteps: Int,
    val score: Int,
    val daily: DailyChallenge? = null,
) {
    val stepsTaken: Int get() = chain.size - 1
    val isOptimal: Boolean get() = stepsTaken == optimalSteps

    /** A shortest chain between the same words, for a daily solved the long way; else null. */
    fun bestPath(graph: WordGraph): List<String>? =
        if (daily == null || isOptimal) null else graph.shortestPath(chain.first(), chain.last())

    /** The daily's result without its letters, in the text iOS and the web share; else null. */
    val shareText: String?
        get() {
            if (daily == null) return null
            val moves = if (stepsTaken == 1) "move" else "moves"
            val tiles = chain.zipWithNext { before, after ->
                before.zip(after) { a, b -> if (a == b) "⬜" else "🟩" }.joinToString("")
            }
            return """
                |Word Chains Daily Challenge · ${daily.day} · ${daily.difficulty.label}
                |$stepsTaken $moves · $score points
                |
                |${tiles.joinToString("\n|")}
            """.trimMargin()
        }
}

/** What the player keeps between launches. */
data class SoloStats(
    val puzzlesSolved: Int = 0,
    val optimalSolves: Int = 0,
    val bestStreak: Int = 0,
    val totalScore: Int = 0,
    val dailyResults: Map<DailyChallenge, PuzzleResult> = emptyMap(),
    val bestSprints: Map<Difficulty, Int> = emptyMap(),
) {
    /** [streak] is the puzzles solved since launch, this one included. */
    fun solved(result: PuzzleResult, streak: Int): SoloStats = copy(
        puzzlesSolved = puzzlesSolved + 1,
        optimalSolves = optimalSolves + if (result.isOptimal) 1 else 0,
        bestStreak = maxOf(bestStreak, streak),
        totalScore = totalScore + result.score,
        dailyResults = if (result.daily == null) dailyResults else dailyResults + (result.daily to result),
    )

    fun bestSprint(difficulty: Difficulty): Int = bestSprints[difficulty] ?: 0

    fun sprinted(difficulty: Difficulty, score: Int): SoloStats =
        if (score > bestSprint(difficulty)) copy(bestSprints = bestSprints + (difficulty to score)) else this
}
