package com.muchq.games.wordchains

enum class InputResult {
    VALID,
    REACHED_TARGET,
    WRONG_LENGTH,
    ALREADY_USED,
    NOT_IN_DICTIONARY,
    NOT_ONE_LETTER_AWAY,
    GAME_COMPLETE,
    NO_ROUTE,
    TIME_UP,
    SKIPPED,
}

/** What the screen shows. Quick Play has neither a [daily] nor a [sprint]. */
data class GameState(
    val puzzle: Puzzle,
    val chain: List<String> = listOf(puzzle.start),
    val daily: DailyChallenge? = null,
    val sprint: Sprint? = null,
    val lastResult: InputResult? = null,
) {
    val isSolved: Boolean get() = chain.last() == puzzle.target

    /** Solved, or out of time. */
    val isComplete: Boolean get() = isSolved || sprint?.summary != null
    val hintsAllowed: Boolean get() = daily == null && sprint == null
    val canUndo: Boolean get() = !isComplete && chain.size > 1
    val canSkip: Boolean get() = !isComplete && sprint != null && sprint.skipsLeft > 0

    /** The puzzle as solved; null until it is. */
    val result: PuzzleResult?
        get() = if (!isSolved) null else PuzzleResult(
            chain, puzzle.optimalSteps, scoreFor(chain.size, puzzle.optimalLength), daily,
        )

    val feedback: String
        get() = when (lastResult) {
            InputResult.WRONG_LENGTH -> "Must be ${puzzle.difficulty.letterCount} letters"
            InputResult.ALREADY_USED -> "Already in the chain"
            InputResult.NOT_IN_DICTIONARY -> "Not in dictionary"
            InputResult.NOT_ONE_LETTER_AWAY -> "Change exactly one letter"
            InputResult.NO_ROUTE -> "No unused route. Undo to try another path."
            InputResult.TIME_UP -> "Time's up"
            InputResult.SKIPPED -> "Skipped, −${Sprint.SKIP_PENALTY} points. " + when (val left = sprint?.skipsLeft ?: 0) {
                0 -> "No skips left"
                1 -> "1 skip left"
                else -> "$left skips left"
            }
            InputResult.VALID, InputResult.REACHED_TARGET, InputResult.GAME_COMPLETE, null -> ""
        }
}
