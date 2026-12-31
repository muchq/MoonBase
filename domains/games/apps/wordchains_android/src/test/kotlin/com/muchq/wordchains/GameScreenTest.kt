package com.muchq.wordchains

import android.content.Intent
import androidx.activity.ComponentActivity
import androidx.compose.ui.test.junit4.v2.createAndroidComposeRule
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.platform.UriHandler
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.SemanticsMatcher.Companion.expectValue
import androidx.compose.ui.test.SemanticsMatcher.Companion.keyIsDefined
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertHeightIsAtLeast
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.hasContentDescription
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.dp
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTextInput
import androidx.lifecycle.Lifecycle
import com.muchq.games.wordchains.DailyChallenge
import com.muchq.games.wordchains.Difficulty
import com.muchq.games.wordchains.PuzzleResult
import com.muchq.games.wordchains.SoloStats
import com.muchq.wordchains.ui.HelpScreen
import com.muchq.wordchains.ui.WordChainsApp
import com.muchq.wordchains.ui.WordChainsTheme
import java.time.LocalDate
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import org.assertj.core.api.Assertions.assertThat
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

/** The game screen, its text at its real size, on a [Phone], whose every medium puzzle is the same one. */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(application = android.app.Application::class, qualifiers = "w360dp-h720dp-xxhdpi")
class GameScreenTest {
    @get:Rule
    val screen = createAndroidComposeRule<ComponentActivity>()
    private lateinit var phone: Phone

    private fun open(store: FakeStore = FakeStore(), fontScale: Float = 1f) {
        phone = Phone(CoroutineScope(Dispatchers.Unconfined), store)
        screen.setContent {
            val density = Density(LocalDensity.current.density, fontScale)
            CompositionLocalProvider(LocalDensity provides density) { WordChainsApp(phone.app) }
        }
    }

    private fun tap(label: String) = screen.onNodeWithContentDescription(label).performClick()

    private fun tapText(text: String) = screen.onNodeWithText(text).performScrollTo().performClick()

    /** Opens on a saved daily that took [chain], when the shortest took four steps. */
    private fun openSolved(vararg chain: String) {
        val daily = DailyChallenge(LocalDate.of(2027, 1, 9), Difficulty.MEDIUM)
        open(FakeStore(SoloStats(dailyResults = mapOf(daily to PuzzleResult(chain.toList(), 4, 100, daily)))))
        tapText("Daily Challenge")
        tapText("View Result")
    }

    private fun play(mode: Mode) = screen.runOnUiThread {
        phone.app.mode = mode
        phone.app.play()
    }

    private fun solve() {
        screen.runOnUiThread { phone.solve() }
        screen.waitForIdle()
    }

    @Test
    fun `the finished chain shows for a moment before its result`() {
        open()
        play(Mode.QUICK_PLAY)
        solve()
        screen.onNodeWithText("Optimal!").assertDoesNotExist()
        screen.mainClock.advanceTimeBy(600)
        screen.onNodeWithText("Optimal!").assertExists()
    }

    @Test
    fun `the same puzzle dealt again starts afresh`() {
        open()
        play(Mode.QUICK_PLAY)
        solve()
        screen.mainClock.advanceTimeBy(600)
        screen.onNodeWithText("New Puzzle").performClick()
        screen.waitForIdle()
        solve()
        screen.onNodeWithText("Optimal!").assertDoesNotExist()
    }

    @Test
    fun `a sprint celebrates a solve, keeps the field, and moves on`() {
        open()
        play(Mode.TIME_ATTACK)
        solve()
        screen.onNodeWithText("Solved! +150").assertExists()
        screen.onNodeWithTag("word").assertExists()
        phone.elapsed += 1.seconds
        screen.mainClock.advanceTimeBy(300)
        screen.onNodeWithText("Solved! +150").assertDoesNotExist()
    }

    @Test
    fun `a sprint's solve is not a result, even of a puzzle just solved`() {
        open()
        play(Mode.QUICK_PLAY)
        solve()
        screen.mainClock.advanceTimeBy(600)
        play(Mode.TIME_ATTACK)
        solve()
        screen.onNodeWithText("Solved! +150").assertExists()
    }

    @Test
    fun `the buttons beside the field submit and undo`() {
        open()
        play(Mode.QUICK_PLAY)
        screen.onNodeWithTag("word").performTextInput("cord")
        tap("Submit")
        assertThat(phone.app.state!!.chain).containsExactly("cold", "cord")
        tap("Undo")
        assertThat(phone.app.state!!.chain).containsExactly("cold")
    }

    @Test
    fun `stats that can't be read are offered again, not replaced`() {
        val saved = SoloStats(puzzlesSolved = 7)
        val store = FakeStore(saved, isUnreadable = true)
        open(store)
        tapText("Try again")
        screen.onNodeWithText("Try again").assertExists()
        assertThat(store.saved.value).isEqualTo(saved)
        store.isUnreadable = false
        tapText("Try again")
        assertThat(phone.app.screen).isEqualTo(Screen.Menu)
        assertThat(phone.app.stats).isEqualTo(saved)
    }

    @Test
    fun `a difficulty tile chooses its difficulty`() {
        open()
        tapText("Easy")
        screen.onNodeWithText("Easy").assertIsSelected()
        tapText("Play")
        assertThat(phone.app.state!!.puzzle.difficulty).isEqualTo(Difficulty.EASY)
    }

    @Test
    fun `every screen has a way back to the menu`() {
        open()
        val app = phone.app
        fun onMenu() = assertThat(app.screen).isEqualTo(Screen.Menu)
        tap("Help")
        tap("Back to menu")
        onMenu()
        play(Mode.QUICK_PLAY)
        tap("Back to menu")
        onMenu()
        play(Mode.QUICK_PLAY)
        solve()
        screen.mainClock.advanceTimeBy(600)
        tapText("Back to Menu")
        onMenu()
        play(Mode.TIME_ATTACK)
        screen.waitForIdle()
        phone.elapsed += 150.seconds
        screen.mainClock.advanceTimeBy(300)
        tapText("Back to Menu")
        onMenu()
    }

    @Test
    fun `one step over is a great job, and the best path is there to see`() {
        openSolved("cold", "cord", "card", "ward", "wars", "warm")
        screen.onNodeWithText("Great Job!").assertExists()
        tapText("Show Best Path")
        screen.onNodeWithText("Best Path").assertExists()
        screen.onNodeWithText("Show Best Path").assertDoesNotExist()
    }

    @Test
    fun `the long way round is complete`() {
        openSolved("cold", "cord", "card", "ward", "word", "worm", "warm")
        screen.onNodeWithText("Complete!").assertExists()
    }

    @Test
    fun `a solved daily is shared without its letters and stays viewable`() {
        open()
        play(Mode.DAILY)
        solve()
        screen.mainClock.advanceTimeBy(600)
        tapText("Share Result")
        val chooser = shadowOf(screen.activity).nextStartedActivity
        @Suppress("DEPRECATION")
        val sent = chooser.getParcelableExtra<Intent>(Intent.EXTRA_INTENT)!!
        assertThat(sent.type).isEqualTo("text/plain")
        assertThat(sent.getStringExtra(Intent.EXTRA_TEXT)).isEqualTo(phone.app.state!!.result!!.shareText)
        tapText("Back to Menu")
        tapText("View Result")
        screen.onNodeWithText("Share Result").assertExists()
    }

    @Test
    fun `coming back on a new day brings a new daily`() {
        open()
        play(Mode.DAILY)
        solve()
        screen.runOnUiThread { phone.app.menu() }
        screen.onNodeWithText("View Result").assertExists()
        screen.activityRule.scenario.moveToState(Lifecycle.State.STARTED)
        phone.today = phone.today.plusDays(1)
        screen.activityRule.scenario.moveToState(Lifecycle.State.RESUMED)
        screen.onNodeWithText("View Result").assertDoesNotExist()
    }

    @Test
    fun `typing carries on after a hint's last letter`() {
        open()
        play(Mode.QUICK_PLAY)
        tap("Hint")
        screen.onNodeWithTag("word").assert(expectValue(SemanticsProperties.TextSelectionRange, TextRange(4)))
    }

    @Test
    fun `a screen reader hears each accepted word and how a game ends`() {
        open()
        play(Mode.QUICK_PLAY)
        screen.runOnUiThread { phone.enter("cord") }
        screen.onNode(hasContentDescription("cord") and keyIsDefined(SemanticsProperties.LiveRegion)).assertExists()
        screen.runOnUiThread { phone.enter("card", "ward", "warm") }
        screen.waitForIdle()
        screen.mainClock.advanceTimeBy(600)
        screen.onNode(expectValue(SemanticsProperties.PaneTitle, "Optimal!")).assertExists()
    }

    /** As with the keyboard up at the largest text size. */
    @Test
    @Config(qualifiers = "w320dp-h300dp-xhdpi")
    fun `a short screen still shows the chain and the whole field`() {
        open(fontScale = 2f)
        play(Mode.QUICK_PLAY)
        screen.waitForIdle()
        screen.mainClock.advanceTimeBy(1_000)
        screen.onNodeWithTag("word").assertIsDisplayed().assertHeightIsAtLeast(56.dp)
        screen.onNodeWithContentDescription("Target: warm").assertIsDisplayed()
    }

    @Test
    @Config(qualifiers = "ar-ldrtl-w360dp-h720dp-xxhdpi")
    fun `words read left to right in every locale`() {
        open()
        play(Mode.QUICK_PLAY)
        val undo = screen.onNodeWithContentDescription("Undo").fetchSemanticsNode().boundsInRoot
        val submit = screen.onNodeWithContentDescription("Submit").fetchSemanticsNode().boundsInRoot
        assertThat(undo.left).isLessThan(submit.left)
    }

    @Test
    fun `a phone with no browser can still tap the privacy policy`() {
        val noBrowser = object : UriHandler {
            override fun openUri(uri: String) = throw IllegalArgumentException("Can't open $uri.")
        }
        screen.setContent { CompositionLocalProvider(LocalUriHandler provides noBrowser) { WordChainsTheme { HelpScreen {} } } }
        tapText("Privacy policy")
        screen.onNodeWithText("Privacy policy").assertExists()
    }
}
