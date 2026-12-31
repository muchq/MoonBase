package com.muchq.wordchains.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.muchq.games.wordchains.Difficulty
import com.muchq.wordchains.Mode
import com.muchq.wordchains.R
import com.muchq.wordchains.WordChains

@Composable
fun MenuScreen(app: WordChains) = CardScreen {
    Box(Modifier.fillMaxWidth()) {
        Column(
            Modifier.align(Alignment.Center).padding(horizontal = 48.dp),
            horizontalAlignment = Alignment.CenterHorizontally,
        ) {
            Text(
                "Word Chains",
                Modifier.semantics { heading() },
                fontWeight = FontWeight.Bold,
                textAlign = TextAlign.Center,
                style = MaterialTheme.typography.headlineLarge,
            )
            Text(
                "Change one letter at a time",
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                textAlign = TextAlign.Center,
            )
        }
        IconButton(app::help, Modifier.align(Alignment.TopEnd)) {
            Icon(painterResource(R.drawable.ic_help), "Help", tint = MaterialTheme.colorScheme.primary)
        }
    }

    SectionCard("Game Mode") {
        Column(Modifier.selectableGroup()) { Mode.entries.forEach { ModeRow(app, it) } }
    }

    SectionCard("Difficulty") {
        Row(Modifier.selectableGroup(), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            Difficulty.entries.forEach { DifficultyTile(app, it, Modifier.weight(1f)) }
        }
    }

    if (app.mode == Mode.DAILY && app.solvedToday != null) {
        PrimaryButton("View Result", R.drawable.ic_check_circle, app::play)
    } else {
        PrimaryButton("Play", R.drawable.ic_play, app::play)
    }

    SectionCard("Stats") {
        Stats(
            "Solved" to "${app.stats.puzzlesSolved}",
            "Optimal" to "${app.stats.optimalSolves}",
            "Best Streak" to "${app.stats.bestStreak}",
            "Score" to "${app.stats.totalScore}",
        )
    }
}

@Composable
private fun ModeRow(app: WordChains, mode: Mode) {
    val selected = app.mode == mode
    val accent = MaterialTheme.colorScheme.primary
    Row(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp))
            .selectable(selected, role = Role.RadioButton) { app.mode = mode }.padding(12.dp),
        horizontalArrangement = Arrangement.spacedBy(14.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Surface(
            shape = RoundedCornerShape(10.dp),
            color = if (selected) accent else accent.copy(alpha = 0.12f),
            contentColor = if (selected) MaterialTheme.colorScheme.onPrimary else accent,
        ) {
            val icon = when (mode) {
                Mode.QUICK_PLAY -> R.drawable.ic_shuffle
                Mode.DAILY -> R.drawable.ic_today
                Mode.TIME_ATTACK -> R.drawable.ic_timer
            }
            Icon(painterResource(icon), contentDescription = null, Modifier.padding(6.dp))
        }
        Column(Modifier.weight(1f)) {
            Text(mode.label, fontWeight = FontWeight.SemiBold, style = MaterialTheme.typography.titleMedium)
            if (mode == Mode.DAILY && app.solvedToday != null) {
                Text("Solved today", color = palette.start, style = MaterialTheme.typography.labelMedium)
            }
        }
        if (selected) Icon(painterResource(R.drawable.ic_check_circle), contentDescription = null, tint = accent)
    }
}

@Composable
private fun DifficultyTile(app: WordChains, difficulty: Difficulty, modifier: Modifier) {
    val selected = app.difficulty == difficulty
    Surface(
        modifier.selectable(selected, role = Role.RadioButton) { app.difficulty = difficulty },
        shape = RoundedCornerShape(12.dp),
        color = difficulty.color.copy(alpha = 0.1f),
        contentColor = difficulty.color,
        border = BorderStroke(2.dp, if (selected) difficulty.color else Color.Transparent),
    ) {
        Column(Modifier.padding(vertical = 14.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            FittedText(difficulty.label, MaterialTheme.typography.bodyLarge, fontWeight = FontWeight.SemiBold)
            FittedText("${difficulty.letterCount} letters", MaterialTheme.typography.labelMedium)
        }
    }
}
