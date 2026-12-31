package com.muchq.wordchains.ui

import androidx.annotation.DrawableRes
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.muchq.games.wordchains.Sprint
import com.muchq.wordchains.BuildConfig
import com.muchq.wordchains.R

@Composable
fun HelpScreen(onBack: () -> Unit) = CardScreen {
    val links = LocalUriHandler.current
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        IconButton(onBack) { Icon(painterResource(R.drawable.ic_back), "Back to menu") }
        Text(
            "Help",
            Modifier.semantics { heading() },
            fontWeight = FontWeight.Bold,
            style = MaterialTheme.typography.headlineMedium,
        )
    }
    SectionCard("How to play") {
        Text(
            "Reach the target by changing exactly one letter at a time. Every step must be a real word of the " +
                "same length that you haven’t used in this chain.",
        )
        Text("CAT → COT → DOT → DOG", fontFamily = FontFamily.Monospace, fontWeight = FontWeight.Bold)
    }
    SectionCard("Controls") {
        Control(R.drawable.ic_submit, "Submit", "Type the next word, then tap Submit or press Go.")
        Control(R.drawable.ic_undo, "Undo", "Take back your last word and try a different route.")
        Control(R.drawable.ic_hint, "Hint", "In Quick Play, fill in a suggested next word. Submit it when you’re ready.")
        Control(
            R.drawable.ic_skip,
            "Skip",
            "In Time Attack, pass over a puzzle for the next one. It costs ${Sprint.SKIP_PENALTY} points, even below " +
                "zero, and a sprint has ${Sprint.SKIP_LIMIT}.",
        )
    }
    val openPolicy = {
        try {
            links.openUri("https://wordchains.uk/privacy")
        } catch (_: IllegalArgumentException) {
            // Nothing on the phone opens web pages.
        }
    }
    TextButton(openPolicy) { Text("Privacy policy") }
    Text(
        "Version ${BuildConfig.VERSION_NAME}",
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        style = MaterialTheme.typography.labelMedium,
    )
}

@Composable
private fun Control(@DrawableRes icon: Int, name: String, does: String) =
    Row(Modifier.semantics(mergeDescendants = true) {}, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        Icon(painterResource(icon), contentDescription = null, tint = MaterialTheme.colorScheme.primary)
        Column {
            Text(name, fontWeight = FontWeight.SemiBold)
            Text(does, color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
    }
