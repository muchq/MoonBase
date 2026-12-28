package com.muchq.games.wordchains

import kotlin.time.Duration
import kotlin.time.Duration.Companion.milliseconds
import kotlin.time.Duration.Companion.seconds

/** One Time Attack. Times are on [Game]'s clock. */
data class Sprint(
    val deadline: Duration,
    /** Whole seconds left at the last tick, 0 only once time is up. */
    val secondsLeft: Int,
    /** Each solved puzzle's chain, in the order they were solved. */
    val chains: List<List<String>> = emptyList(),
    val score: Int = 0,
    val skips: Int = 0,
    /** When a solved puzzle gives way to the next; null while one is in play. */
    val advanceAt: Duration? = null,
    /** Set once time is up. */
    val summary: SprintSummary? = null,
) {
    val skipsLeft: Int get() = SKIP_LIMIT - skips

    companion object {
        /** A free skip would let a sprint reroll for an easy puzzle. */
        const val SKIP_PENALTY = 50
        const val SKIP_LIMIT = 2

        /** How long a solved puzzle stays on screen before the next one. */
        val CELEBRATION = 800.milliseconds

        /** Longer words take longer to change, so they get a longer sprint. */
        fun length(difficulty: Difficulty): Duration = when (difficulty) {
            Difficulty.EASY -> 120.seconds
            Difficulty.MEDIUM -> 150.seconds
            Difficulty.HARD -> 210.seconds
        }
    }
}

/** [best] includes this sprint. */
data class SprintSummary(val solved: Int, val score: Int, val best: Int, val isNewBest: Boolean)
