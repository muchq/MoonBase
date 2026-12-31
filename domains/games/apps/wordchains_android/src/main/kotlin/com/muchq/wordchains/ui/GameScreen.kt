package com.muchq.wordchains.ui

import androidx.annotation.DrawableRes
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.IconButtonDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.testTag
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.muchq.games.wordchains.GameState
import com.muchq.games.wordchains.InputResult
import com.muchq.games.wordchains.Sprint
import com.muchq.wordchains.R
import com.muchq.wordchains.WordChains
import kotlin.time.Duration
import kotlin.time.Duration.Companion.milliseconds
import kotlinx.coroutines.delay

/** How long a finished chain stays up before its result. */
private val RESULT_DELAY = 500.milliseconds
private val TICK = 200.milliseconds

@Composable
fun GameScreen(app: WordChains) {
    val game = app.state ?: return
    val sprint = game.sprint
    if (sprint != null && sprint.summary == null) {
        LaunchedEffect(sprint.deadline) {
            while (true) {
                app.tick()
                delay(TICK)
            }
        }
    }
    // Remembered only while the puzzle is solved, so the next one starts on the board.
    val solved = if (sprint == null) game.result else null
    val showResult = solved != null && elapsed(RESULT_DELAY)
    when {
        sprint?.summary != null -> SprintScreen(app, game.puzzle.difficulty, sprint)
        solved != null && showResult -> ResultScreen(app, solved)
        else -> Board(app, game)
    }
}

/** Whether this has been on screen for [duration]. */
@Composable
private fun elapsed(duration: Duration): Boolean {
    var elapsed by rememberSaveable { mutableStateOf(false) }
    LaunchedEffect(Unit) {
        delay(duration)
        elapsed = true
    }
    return elapsed
}

@Composable
private fun Board(app: WordChains, game: GameState) {
    BoxWithConstraints(Modifier.fillMaxSize().background(MaterialTheme.colorScheme.surface).safeDrawingPadding()) {
        // With large text or in landscape, the keyboard leaves no room for a fixed header.
        val isShort = maxHeight < 300.dp * LocalDensity.current.fontScale
        Column { BoardRows(app, game, isShort) }
    }
}

@Composable
private fun ColumnScope.BoardRows(app: WordChains, game: GameState, isShort: Boolean) {
    if (!isShort) {
        Header(app, game)
        HorizontalDivider()
    }
    Box(
        Modifier.weight(1f).fillMaxWidth().background(MaterialTheme.colorScheme.background),
        contentAlignment = Alignment.TopCenter,
    ) {
        Chain(game) { if (isShort) Header(app, game) }
        if (game.sprint != null && game.isSolved) SolvedBadge(game, Modifier.align(Alignment.Center))
    }
    HorizontalDivider()
    game.sprint?.let { SprintBar(it) }
    // It stays through a sprint's solves, so the keyboard does too.
    if (game.sprint != null || !game.isSolved) WordEditor(app, game)
}

@Composable
private fun Header(app: WordChains, game: GameState) {
    Row(Modifier.padding(start = 4.dp, end = 20.dp, top = 4.dp, bottom = 8.dp)) {
        IconButton(app::menu) { Icon(painterResource(R.drawable.ic_back), "Back to menu") }
        Column(Modifier.weight(1f).padding(top = 10.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Text(
                "${app.mode.label} · ${game.puzzle.difficulty.label}",
                Modifier.semantics { heading() },
                fontWeight = FontWeight.SemiBold,
                style = MaterialTheme.typography.titleMedium,
            )
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Text(
                    "${game.puzzle.start.uppercase()} → ${game.puzzle.target.uppercase()}",
                    Modifier.weight(1f)
                        .clearAndSetSemantics { contentDescription = "From ${game.puzzle.start} to ${game.puzzle.target}" },
                    color = MaterialTheme.colorScheme.primary,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                )
                val steps = game.chain.size - 1
                Text(if (steps == 1) "1 step" else "$steps steps", color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }
    }
}

@Composable
private fun Chain(game: GameState, above: @Composable () -> Unit) {
    val scroll = rememberScrollState()
    LaunchedEffect(game.chain, scroll.maxValue) { scroll.animateScrollTo(scroll.maxValue) }
    Column(
        Modifier.fillMaxWidth().verticalScroll(scroll).padding(vertical = 12.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        above()
        game.chain.forEachIndexed { index, word ->
            if (index > 0) Link()
            val border = when {
                index == 0 -> palette.start
                index == game.chain.lastIndex && !game.isSolved -> MaterialTheme.colorScheme.primary
                else -> Color.Transparent
            }
            Word(word, previous = game.chain.getOrNull(index - 1), border)
        }
        if (!game.isSolved) {
            Link()
            Word(game.puzzle.target, previous = null, MaterialTheme.colorScheme.outlineVariant, isTarget = true)
        }
    }
}

@Composable
private fun Link() = Box(
    Modifier.padding(vertical = 4.dp).size(width = 4.dp, height = 14.dp)
        .background(MaterialTheme.colorScheme.primary.copy(alpha = 0.5f), CircleShape),
)

/** A word in tiles, the letter that changed from [previous] picked out. */
@Composable
private fun Word(word: String, previous: String?, border: Color, isTarget: Boolean = false) {
    val accent = MaterialTheme.colorScheme.primary
    Row(
        Modifier.clearAndSetSemantics { contentDescription = if (isTarget) "Target: $word" else word },
        horizontalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        word.forEachIndexed { index, letter ->
            val changed = previous != null && previous[index] != letter
            Surface(
                shape = RoundedCornerShape(10.dp),
                color = if (isTarget) Color.Transparent else MaterialTheme.colorScheme.surface,
                border = BorderStroke(2.dp, border),
            ) {
                Text(
                    letter.uppercase(),
                    Modifier.background(if (changed) accent.copy(alpha = 0.12f) else Color.Transparent)
                        .padding(horizontal = 12.dp, vertical = 6.dp),
                    color = when {
                        changed -> accent
                        isTarget -> MaterialTheme.colorScheme.onSurfaceVariant
                        else -> MaterialTheme.colorScheme.onSurface
                    },
                    fontFamily = FontFamily.Monospace,
                    fontSize = 24.sp,
                    fontWeight = FontWeight.Bold,
                )
            }
        }
    }
}

@Composable
private fun SolvedBadge(game: GameState, modifier: Modifier) = Surface(
    modifier.semantics { liveRegion = LiveRegionMode.Polite },
    shape = CircleShape,
    shadowElevation = 4.dp,
) {
    Text(
        "Solved! +${game.result?.score}",
        Modifier.padding(horizontal = 20.dp, vertical = 10.dp),
        color = palette.start,
        fontWeight = FontWeight.Bold,
        style = MaterialTheme.typography.titleLarge,
    )
}

@Composable
private fun SprintBar(sprint: Sprint) {
    val left = sprint.secondsLeft
    val solved = sprint.chains.size
    val spoken = "$left seconds left, $solved solved, ${sprint.score} points"
    Row(
        Modifier.fillMaxWidth().padding(top = 10.dp).clearAndSetSemantics {
            contentDescription = spoken
            testTag = "sprint"
        },
    ) {
        val clock = when {
            left <= 10 -> MaterialTheme.colorScheme.error
            left <= 30 -> palette.warning
            else -> MaterialTheme.colorScheme.primary
        }
        SprintNumber(R.drawable.ic_timer, "${left}s", clock, Modifier.weight(1f))
        SprintNumber(R.drawable.ic_check_circle, "$solved", MaterialTheme.colorScheme.onSurface, Modifier.weight(1f))
        SprintNumber(R.drawable.ic_points, "${sprint.score}", MaterialTheme.colorScheme.onSurface, Modifier.weight(1f))
    }
}

@Composable
private fun SprintNumber(@DrawableRes icon: Int, value: String, color: Color, modifier: Modifier) = Row(
    modifier,
    horizontalArrangement = Arrangement.spacedBy(6.dp, Alignment.CenterHorizontally),
    verticalAlignment = Alignment.CenterVertically,
) {
    Icon(painterResource(icon), contentDescription = null, Modifier.size(20.dp), tint = color)
    Text(value, color = color, fontWeight = FontWeight.Bold, style = MaterialTheme.typography.titleMedium)
}

@Composable
private fun WordEditor(app: WordChains, game: GameState) {
    val haptics = LocalHapticFeedback.current
    val submit = {
        when (app.submit()) {
            InputResult.VALID -> haptics.performHapticFeedback(HapticFeedbackType.SegmentTick)
            InputResult.REACHED_TARGET -> haptics.performHapticFeedback(HapticFeedbackType.Confirm)
            null, InputResult.GAME_COMPLETE -> {}
            else -> haptics.performHapticFeedback(HapticFeedbackType.Reject)
        }
    }
    Column(
        Modifier.fillMaxWidth().padding(horizontal = 8.dp, vertical = 10.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        // Always there, so the field doesn't move when a message comes or goes.
        Text(
            game.feedback,
            Modifier.padding(horizontal = 12.dp).semantics {
                liveRegion = LiveRegionMode.Polite
                // Read out in place of a message: the word just accepted, or gone back to.
                if (game.feedback.isEmpty() && game.chain.size > 1) contentDescription = game.chain.last()
            },
            color = if (game.lastResult == InputResult.SKIPPED) palette.warning else MaterialTheme.colorScheme.error,
            fontWeight = FontWeight.Medium,
        )
        Row(Modifier.widthIn(max = 600.dp), verticalAlignment = Alignment.CenterVertically) {
            Control(R.drawable.ic_undo, "Undo", MaterialTheme.colorScheme.primary, game.canUndo, app::undo)
            WordField(app, submit, Modifier.weight(1f).padding(horizontal = 4.dp))
            Control(R.drawable.ic_submit, "Submit", MaterialTheme.colorScheme.primary, app.word.isNotBlank(), submit)
            if (game.hintsAllowed) Control(R.drawable.ic_hint, "Hint", palette.hint, true, app::hint)
            if (game.sprint != null) {
                val label = "Skip, costs ${Sprint.SKIP_PENALTY} points"
                Control(R.drawable.ic_skip, label, palette.warning, game.canSkip, app::skip)
            }
        }
    }
}

@Composable
private fun WordField(app: WordChains, submit: () -> Unit, modifier: Modifier) {
    val focus = remember { FocusRequester() }
    LaunchedEffect(Unit) { focus.requestFocus() }
    var field by remember { mutableStateOf(TextFieldValue(app.word, TextRange(app.word.length))) }
    // A hint fills the field and a submit empties it; the cursor goes to the end.
    if (field.text != app.word) field = TextFieldValue(app.word, TextRange(app.word.length))
    OutlinedTextField(
        field,
        {
            field = it
            app.type(it.text)
        },
        modifier.focusRequester(focus).testTag("word"),
        placeholder = { Text("Enter a word", maxLines = 1) },
        singleLine = true,
        shape = RoundedCornerShape(12.dp),
        keyboardOptions = KeyboardOptions(
            capitalization = KeyboardCapitalization.None,
            autoCorrectEnabled = false,
            imeAction = ImeAction.Go,
        ),
        keyboardActions = KeyboardActions(onGo = { submit() }),
    )
}

@Composable
private fun Control(@DrawableRes icon: Int, label: String, color: Color, enabled: Boolean, onClick: () -> Unit) =
    IconButton(
        onClick,
        enabled = enabled,
        colors = IconButtonDefaults.iconButtonColors(
            containerColor = color.copy(alpha = 0.12f),
            contentColor = color,
        ),
    ) { Icon(painterResource(icon), label) }
