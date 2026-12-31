package com.muchq.wordchains.ui

import android.content.Context
import android.content.Intent
import androidx.compose.foundation.layout.Column
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.foundation.layout.size
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.paneTitle
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.muchq.games.wordchains.Difficulty
import com.muchq.games.wordchains.PuzzleResult
import com.muchq.games.wordchains.Sprint
import com.muchq.wordchains.R
import com.muchq.wordchains.WordChains

/** A solved puzzle: just now, or a daily from earlier today. */
@Composable
fun ResultScreen(app: WordChains, result: PuzzleResult) = CardScreen {
    val context = LocalContext.current
    val title = when {
        result.isOptimal -> "Optimal!"
        result.stepsTaken == result.optimalSteps + 1 -> "Great Job!"
        else -> "Complete!"
    }
    val daily = result.daily
    Title(
        if (result.isOptimal) R.drawable.ic_star else R.drawable.ic_check_circle,
        title,
        if (daily == null) "${result.chain.first()} → ${result.chain.last()}"
        else "Daily Challenge · ${daily.difficulty.label} · ${daily.day}",
    )
    SectionCard {
        Stats(
            "Steps" to "${result.stepsTaken}",
            "Optimal" to "${result.optimalSteps}",
            "Points" to "+${result.score}",
        )
    }
    SectionCard("Your Chain") { ChainText(result.chain) }

    val bestPath = remember(result) { app.bestPath(result) }
    if (bestPath != null) {
        var shown by rememberSaveable { mutableStateOf(false) }
        if (shown) {
            SectionCard("Best Path") { ChainText(bestPath) }
        } else {
            SecondaryButton("Show Best Path", R.drawable.ic_star) { shown = true }
        }
    }

    val shareText = result.shareText
    if (shareText == null) {
        PrimaryButton("New Puzzle", R.drawable.ic_refresh, app::play)
    } else {
        PrimaryButton("Share Result", R.drawable.ic_share) { context.share(shareText) }
    }
    SecondaryButton("Back to Menu", R.drawable.ic_back, app::menu)
}

/** What a sprint ends on. */
@Composable
fun SprintScreen(app: WordChains, difficulty: Difficulty, sprint: Sprint) = CardScreen {
    val summary = sprint.summary ?: return@CardScreen
    Title(
        if (summary.isNewBest) R.drawable.ic_trophy else R.drawable.ic_timer,
        "Time's up",
        "${difficulty.label} · ${Sprint.length(difficulty).inWholeSeconds} seconds",
    )
    SectionCard {
        Stats("Solved" to "${sprint.chains.size}", "Points" to "${sprint.score}", "Best" to "${summary.best}")
        if (summary.isNewBest) {
            Text(
                "New personal best!",
                Modifier.align(Alignment.CenterHorizontally),
                color = palette.warning,
                fontWeight = FontWeight.SemiBold,
            )
        }
    }
    PrimaryButton("Beat your best", R.drawable.ic_refresh, app::play)
    SecondaryButton("Back to Menu", R.drawable.ic_back, app::menu)
    if (sprint.chains.isNotEmpty()) {
        SectionCard("Your Chains") { sprint.chains.forEach { ChainText(it) } }
    }
}

@Composable
private fun Title(icon: Int, title: String, detail: String) = Column(
    // Replacing the board, it is announced like a new screen.
    Modifier.semantics { paneTitle = title },
    horizontalAlignment = Alignment.CenterHorizontally,
) {
    Icon(painterResource(icon), contentDescription = null, Modifier.size(64.dp), tint = palette.warning)
    Text(
        title,
        Modifier.semantics { heading() },
        fontWeight = FontWeight.Bold,
        style = MaterialTheme.typography.headlineLarge,
    )
    Text(detail, color = MaterialTheme.colorScheme.onSurfaceVariant, textAlign = TextAlign.Center)
}

@Composable
private fun ChainText(chain: List<String>) = Text(chain.joinToString(" → "), fontFamily = FontFamily.Monospace)

private fun Context.share(text: String) {
    val send = Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, text)
    startActivity(Intent.createChooser(send, null))
}
