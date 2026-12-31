package com.muchq.wordchains

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.datastore.core.DataStore
import com.muchq.games.wordchains.DailyChallenge
import com.muchq.games.wordchains.Difficulty
import com.muchq.games.wordchains.Game
import com.muchq.games.wordchains.GameState
import com.muchq.games.wordchains.InputResult
import com.muchq.games.wordchains.PuzzleGenerator
import com.muchq.games.wordchains.PuzzleResult
import com.muchq.games.wordchains.SoloStats
import java.io.IOException
import java.time.LocalDate
import kotlin.time.Duration
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch

enum class Mode(val label: String) {
    QUICK_PLAY("Quick Play"),
    DAILY("Daily Challenge"),
    TIME_ATTACK("Time Attack"),
}

sealed interface Screen {
    data object Loading : Screen

    /** The saved stats can't be read; [WordChains.load] tries again. */
    data object Unreadable : Screen
    data object Menu : Screen
    data object Playing : Screen
    data object Help : Screen

    /** A daily solved earlier. */
    data class Solved(val result: PuzzleResult) : Screen
}

/**
 * What the app shows and what the player can do. It lives as long as the
 * process, so neither rotating the phone nor leaving the app loses a game or
 * cuts off a save. Call it from the main thread.
 */
class WordChains(
    private val scope: CoroutineScope,
    private val store: DataStore<SoloStats>,
    private val elapsed: () -> Duration,
    private val now: () -> LocalDate = LocalDate::now,
    private val loadPuzzles: suspend () -> PuzzleGenerator,
) {
    var screen: Screen by mutableStateOf(Screen.Loading)
        private set
    var mode by mutableStateOf(Mode.QUICK_PLAY)
    var difficulty by mutableStateOf(Difficulty.MEDIUM)
    var stats by mutableStateOf(SoloStats())
        private set
    var state: GameState? by mutableStateOf(null)
        private set

    /** What is in the word field. */
    var word by mutableStateOf("")
        private set
    private var today by mutableStateOf(now())
    private lateinit var game: Game

    init {
        load()
    }

    /** Reads the saved stats and opens the menu. */
    fun load() {
        screen = Screen.Loading
        scope.launch {
            stats = try {
                store.data.first()
            } catch (_: IOException) {
                screen = Screen.Unreadable
                return@launch
            }
            game = Game(loadPuzzles(), stats, elapsed)
            screen = Screen.Menu
        }
    }

    /** Today's result at the chosen difficulty; null until it is solved. */
    val solvedToday: PuzzleResult? get() = stats.dailyResults[DailyChallenge(today, difficulty)]

    /** For when the day may have changed. */
    fun refreshDay() {
        today = now()
    }

    /** Starts the chosen game, or shows the result of a daily already solved. */
    fun play() {
        refreshDay()
        val solved = solvedToday
        if (mode == Mode.DAILY && solved != null) {
            screen = Screen.Solved(solved)
            return
        }
        val started = when (mode) {
            Mode.QUICK_PLAY -> game.startQuickPlay(difficulty)
            Mode.DAILY -> game.startDaily(DailyChallenge(today, difficulty))
            Mode.TIME_ATTACK -> game.startTimeAttack(difficulty)
        }
        if (!started) return
        word = ""
        show()
        screen = Screen.Playing
    }

    fun help() {
        screen = Screen.Help
    }

    /** Leaves a game unfinished: a sprint left part way is not recorded. */
    fun menu() {
        refreshDay()
        screen = Screen.Menu
    }

    fun type(text: String) {
        if (text != word) game.clearFeedback()
        word = text
        show()
    }

    /** Null when there is no word to submit. */
    fun submit(): InputResult? {
        if (word.isBlank()) return null
        val result = game.submit(word)
        word = ""
        show()
        return result
    }

    fun undo() {
        game.undo()
        word = ""
        show()
    }

    fun hint() {
        game.hint()?.let { word = it }
        show()
    }

    fun skip() {
        if (game.skip()) word = ""
        show()
    }

    /** Keeps a sprint's clock; see [Game.tick]. */
    fun tick() {
        game.tick()
        show()
    }

    fun bestPath(result: PuzzleResult): List<String>? = result.bestPath(game.generator.graph)

    private fun show() {
        state = game.state
        if (game.stats == stats) return
        val changed = game.stats
        stats = changed
        scope.launch {
            try {
                store.updateData { changed }
            } catch (_: IOException) {
                // A full phone, say. The next save has these stats too.
            }
        }
    }
}
