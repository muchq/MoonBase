package com.muchq.wordchains.ui

import androidx.annotation.DrawableRes
import androidx.compose.foundation.background
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.TextAutoSize
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.muchq.games.wordchains.Difficulty

/** The iOS app's colors that Material's scheme has no role for. */
class Palette(val start: Color, val warning: Color, val hint: Color)

private val LocalPalette = staticCompositionLocalOf<Palette> { error("no theme") }
val palette: Palette @Composable get() = LocalPalette.current

private val primaryFill = Color(0xFF3C51BE)
private val gradientEnd = Color(0xFF6635A0)

@Composable
fun WordChainsTheme(content: @Composable () -> Unit) {
    val dark = isSystemInDarkTheme()
    val colors = if (dark) {
        darkColorScheme(
            primary = Color(0xFFAAB4FF), onPrimary = Color(0xFF111318), error = Color(0xFFFF7E88),
            background = Color(0xFF111318), surface = Color(0xFF1C1E24), surfaceVariant = Color(0xFF2A2C34),
            onBackground = Color.White, onSurface = Color.White, onSurfaceVariant = Color(0xFFB4B6C0),
        )
    } else {
        lightColorScheme(
            primary = Color(0xFF3347BA), onPrimary = Color.White, error = Color(0xFFB42335),
            background = Color(0xFFF2F2F7), surface = Color.White, surfaceVariant = Color(0xFFF2F2F7),
            onBackground = Color.Black, onSurface = Color.Black, onSurfaceVariant = Color(0xFF5B5D66),
        )
    }
    val palette = if (dark) {
        Palette(start = Color(0xFF65D9A2), warning = Color(0xFFFFB660), hint = Color(0xFF79B4FF))
    } else {
        Palette(start = Color(0xFF146747), warning = Color(0xFF89500C), hint = Color(0xFF215FAC))
    }
    // The app is in English, and its words read left to right, whatever the phone's language.
    CompositionLocalProvider(LocalPalette provides palette, LocalLayoutDirection provides LayoutDirection.Ltr) {
        MaterialTheme(colors, content = content)
    }
}

val Difficulty.color: Color
    @Composable get() = when (this) {
        Difficulty.EASY -> palette.start
        Difficulty.MEDIUM -> palette.warning
        Difficulty.HARD -> MaterialTheme.colorScheme.error
    }

/** A scrolling screen of cards, no wider than reads well on a tablet. */
@Composable
fun CardScreen(content: @Composable ColumnScope.() -> Unit) {
    Column(
        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).safeDrawingPadding(),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Column(
            Modifier.widthIn(max = 600.dp).fillMaxWidth().padding(20.dp),
            verticalArrangement = Arrangement.spacedBy(20.dp),
            horizontalAlignment = Alignment.CenterHorizontally,
            content = content,
        )
    }
}

@Composable
fun SectionCard(title: String? = null, content: @Composable ColumnScope.() -> Unit) {
    Card(
        Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(16.dp),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface),
    ) {
        Column(Modifier.padding(20.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            if (title != null) {
                Text(
                    title,
                    Modifier.semantics { heading() },
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    style = MaterialTheme.typography.labelLarge,
                )
            }
            content()
        }
    }
}

@Composable
fun PrimaryButton(text: String, @DrawableRes icon: Int, onClick: () -> Unit) {
    val shape = RoundedCornerShape(16.dp)
    Button(
        onClick,
        Modifier.fillMaxWidth().heightIn(min = 52.dp)
            .background(Brush.horizontalGradient(listOf(primaryFill, gradientEnd)), shape),
        shape = shape,
        colors = ButtonDefaults.buttonColors(containerColor = Color.Transparent, contentColor = Color.White),
        contentPadding = PaddingValues(horizontal = 16.dp, vertical = 12.dp),
    ) { IconLabel(text, icon) }
}

@Composable
fun SecondaryButton(text: String, @DrawableRes icon: Int, onClick: () -> Unit) {
    OutlinedButton(onClick, Modifier.heightIn(min = 48.dp)) { IconLabel(text, icon) }
}

@Composable
private fun IconLabel(text: String, @DrawableRes icon: Int) {
    Icon(painterResource(icon), contentDescription = null, Modifier.size(20.dp))
    Spacer(Modifier.width(8.dp))
    Text(text, fontWeight = FontWeight.SemiBold, style = MaterialTheme.typography.titleMedium)
}

/** One line, shrunk to fit: a label in a narrow column at a large text size. */
@Composable
fun FittedText(text: String, style: TextStyle, color: Color = Color.Unspecified, fontWeight: FontWeight? = null) = Text(
    text,
    autoSize = TextAutoSize.StepBased(minFontSize = 8.sp, maxFontSize = style.fontSize),
    color = color,
    fontWeight = fontWeight,
    maxLines = 1,
    style = style,
)

/** Numbers side by side, each read out with its label. */
@Composable
fun Stats(vararg stats: Pair<String, String>) {
    Row(Modifier.fillMaxWidth()) {
        stats.forEach { (label, value) ->
            Column(
                Modifier.weight(1f).semantics(mergeDescendants = true) {},
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                FittedText(value, MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
                FittedText(label, MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }
    }
}
