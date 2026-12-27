package com.muchq.games.wordchains

enum class Difficulty(val letterCount: Int) {
    EASY(3),
    MEDIUM(4),
    HARD(5),
}

/** [optimalLength] is the words in the shortest chain, both ends included. */
data class Puzzle(
    val start: String,
    val target: String,
    val optimalLength: Int,
    val difficulty: Difficulty,
) {
    /** Moves in the shortest chain. */
    val optimalSteps: Int get() = optimalLength - 1
}
