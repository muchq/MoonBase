package com.muchq.games.wordchains

import kotlin.time.Duration
import kotlin.time.Duration.Companion.seconds

/**
 * Plays the solo modes. Each move replaces [state], and [stats] when a puzzle
 * or sprint ends; the app shows the one and saves the other. Not thread-safe:
 * call it from one thread.
 *
 * [elapsed] must keep counting while the phone sleeps, or sleep buys a sprint
 * time: on Android, SystemClock.elapsedRealtime().milliseconds, not TimeSource.Monotonic.
 */
class Game(
    val generator: PuzzleGenerator,
    stats: SoloStats = SoloStats(),
    private val elapsed: () -> Duration,
) {
    /** Null until a game starts. */
    var state: GameState? = null
        private set
    var stats: SoloStats = stats
        private set

    /** Puzzles solved since launch. */
    private var streak = 0

    fun startQuickPlay(difficulty: Difficulty): Boolean =
        start(generator.randomPuzzle(difficulty)) { GameState(it) }

    /** False when the day's puzzle is already solved. */
    fun startDaily(challenge: DailyChallenge): Boolean =
        challenge !in stats.dailyResults &&
            start(generator.dailyPuzzle(challenge)) { GameState(it, daily = challenge) }

    fun startTimeAttack(difficulty: Difficulty): Boolean =
        start(generator.randomPuzzle(difficulty)) {
            val length = Sprint.length(difficulty)
            GameState(it, sprint = Sprint(deadline = elapsed() + length, secondsLeft = secondsIn(length)))
        }

    private fun start(puzzle: Puzzle?, newGame: (Puzzle) -> GameState): Boolean {
        state = newGame(puzzle ?: return false)
        return true
    }

    /** Null when no game has started. */
    fun submit(word: String): InputResult? {
        val game = state ?: return null
        if (endIfOver()) return InputResult.TIME_UP
        if (game.isComplete) return InputResult.GAME_COMPLETE
        val next = word.trim().lowercase()
        val refusal = when {
            next.length != game.puzzle.difficulty.letterCount -> InputResult.WRONG_LENGTH
            next in game.chain -> InputResult.ALREADY_USED
            next !in generator.graph -> InputResult.NOT_IN_DICTIONARY
            next !in generator.graph.neighbors(game.chain.last()) -> InputResult.NOT_ONE_LETTER_AWAY
            else -> null
        }
        if (refusal != null) {
            state = game.copy(lastResult = refusal)
            return refusal
        }
        val moved = game.copy(chain = game.chain + next)
        val solved = moved.result
        val result = if (solved == null) InputResult.VALID else InputResult.REACHED_TARGET
        state = moved.copy(lastResult = result, sprint = if (solved == null) moved.sprint else moved.sprint?.solved(solved))
        if (solved != null) stats = stats.solved(solved, ++streak)
        return result
    }

    private fun Sprint.solved(result: PuzzleResult) = copy(
        chains = chains.plusElement(result.chain),
        score = score + result.score,
        advanceAt = elapsed() + Sprint.CELEBRATION,
    )

    /** The next word on a shortest path that reuses none; null, with a message, at a dead end. */
    fun hint(): String? {
        val game = state?.takeIf { it.hintsAllowed && !it.isComplete } ?: return null
        val used = game.chain.dropLast(1).toSet()
        val next = generator.graph.shortestPath(game.chain.last(), game.puzzle.target, avoiding = used)?.get(1)
        state = game.copy(lastResult = if (next == null) InputResult.NO_ROUTE else null)
        return next
    }

    /** Free in every mode: the score is for the chain the player ends with. */
    fun undo() {
        val game = state?.takeIf { it.canUndo } ?: return
        state = game.copy(chain = game.chain.dropLast(1), lastResult = null)
    }

    /** For when the player edits the word the message is about. "Time's up" is about none, and stays. */
    fun clearFeedback() {
        val game = state?.takeIf { it.lastResult != InputResult.TIME_UP } ?: return
        state = game.copy(lastResult = null)
    }

    /** Passes over a sprint's puzzle for the next one, at a cost. */
    fun skip(): Boolean {
        val game = state?.takeIf { it.canSkip } ?: return false
        if (endIfOver()) return false
        val puzzle = generator.randomPuzzle(game.puzzle.difficulty) ?: return false
        val sprint = game.sprint!!
        state = GameState(
            puzzle,
            sprint = sprint.copy(skips = sprint.skips + 1, score = sprint.score - Sprint.SKIP_PENALTY),
            lastResult = InputResult.SKIPPED,
        )
        return true
    }

    /**
     * Moves a sprint along: ends it at the deadline, else brings on the next
     * puzzle once a solve's celebration is over. Call it several times a second.
     */
    fun tick() {
        val game = state ?: return
        val sprint = game.sprint ?: return
        if (endIfOver()) return
        val now = elapsed()
        val ticked = sprint.copy(secondsLeft = secondsIn(sprint.deadline - now))
        val next = if (sprint.advanceAt != null && now >= sprint.advanceAt) {
            generator.randomPuzzle(game.puzzle.difficulty)
        } else {
            null
        }
        if (next != null) {
            state = GameState(next, sprint = ticked.copy(advanceAt = null))
        } else if (ticked != sprint) {
            state = game.copy(sprint = ticked)
        }
    }

    /** Ends the sprint if its time is up; true when it is over. */
    private fun endIfOver(): Boolean {
        val game = state ?: return false
        val sprint = game.sprint ?: return false
        if (sprint.summary != null) return true
        if (elapsed() < sprint.deadline) return false
        val difficulty = game.puzzle.difficulty
        val previous = stats.bestSprint(difficulty)
        stats = stats.sprinted(difficulty, sprint.score)
        val summary = SprintSummary(
            best = stats.bestSprint(difficulty),
            isNewBest = sprint.score > previous,
        )
        state = game.copy(sprint = sprint.copy(secondsLeft = 0, summary = summary), lastResult = InputResult.TIME_UP)
        return true
    }

    /** Rounded up, so only a spent clock reads 0. */
    private fun secondsIn(duration: Duration): Int {
        val whole = duration.inWholeSeconds
        return (if (duration > whole.seconds) whole + 1 else whole).toInt()
    }
}
