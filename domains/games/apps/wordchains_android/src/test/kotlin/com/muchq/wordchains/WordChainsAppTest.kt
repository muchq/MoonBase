package com.muchq.wordchains

import android.content.Intent
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.junit4.v2.createAndroidComposeRule
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performImeAction
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTextInput
import org.assertj.core.api.Assertions.assertThat
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

/** Plays the real app, with the words it ships. */
@RunWith(RobolectricTestRunner::class)
@Config(qualifiers = "w360dp-h720dp-xxhdpi")
class WordChainsAppTest {
    @get:Rule
    val screen = createAndroidComposeRule<MainActivity>()

    private val app get() = (screen.activity.application as WordChainsApplication).wordChains

    private fun pressBack() {
        screen.waitForIdle()
        screen.runOnUiThread { screen.activity.onBackPressedDispatcher.onBackPressed() }
        screen.waitForIdle()
    }

    private fun openMenu() = screen.waitUntil(30_000) { app.screen == Screen.Menu }

    private fun play(mode: String) {
        openMenu()
        screen.onNodeWithText(mode).performClick()
        screen.onNodeWithText("Play").performScrollTo().performClick()
    }

    private fun enter(word: String) {
        screen.onNodeWithTag("word").performTextInput(word)
        screen.onNodeWithTag("word").performImeAction()
    }

    private fun solve() {
        val puzzle = app.state!!.puzzle
        val shipped = com.muchq.games.wordchains.WordGraph(
            screen.activity.assets.open("words.txt").reader().readLines().filter { it.length == puzzle.start.length },
        )
        shipped.shortestPath(puzzle.start, puzzle.target)!!.drop(1).forEach(::enter)
    }

    @Test
    fun `Quick Play, solved from the keyboard, ends on its result`() {
        play("Quick Play")
        screen.onNodeWithContentDescription("Submit").assertIsNotEnabled()
        screen.onNodeWithContentDescription("Undo").assertIsNotEnabled()
        solve()
        screen.waitUntil(5_000) { screen.onAllNodes(hasText("Optimal!")).fetchSemanticsNodes().isNotEmpty() }
        screen.onNodeWithText("+150").assertIsDisplayed()
        screen.onNodeWithText("New Puzzle").performScrollTo().performClick()
        assertThat(app.state!!.isSolved).isFalse()
        screen.onNodeWithTag("word").assertIsDisplayed()
    }

    @Test
    fun `a refused word says why, out loud`() {
        play("Quick Play")
        enter("zzzz")
        screen.onNodeWithText("Not in dictionary").assertIsDisplayed()
        screen.onNode(SemanticsMatcher.keyIsDefined(SemanticsProperties.LiveRegion)).assertExists()
    }

    @Test
    fun `only Quick Play has hints and only Time Attack has skips`() {
        play("Quick Play")
        screen.onNodeWithContentDescription("Hint").performClick()
        screen.onNodeWithContentDescription("Submit").assertIsEnabled()
        screen.onNodeWithContentDescription("Skip, costs 50 points").assertDoesNotExist()
        pressBack()
        play("Time Attack")
        screen.onNodeWithContentDescription("Hint").assertDoesNotExist()
        screen.onNodeWithContentDescription("Skip, costs 50 points").performClick()
        screen.onNodeWithText("Skipped, −50 points. 1 skip left").assertIsDisplayed()
        pressBack()
        play("Daily Challenge")
        screen.onNodeWithContentDescription("Hint").assertDoesNotExist()
        screen.onNodeWithContentDescription("Skip, costs 50 points").assertDoesNotExist()
    }

    @Test
    fun `a solved daily is shared without its letters and stays viewable`() {
        play("Daily Challenge")
        solve()
        screen.waitUntil(5_000) { screen.onAllNodes(hasText("Share Result")).fetchSemanticsNodes().isNotEmpty() }
        screen.onNodeWithText("Share Result").performScrollTo().performClick()
        val chooser = shadowOf(screen.activity).nextStartedActivity
        @Suppress("DEPRECATION")
        val sent = chooser.getParcelableExtra<Intent>(Intent.EXTRA_INTENT)!!
        assertThat(sent.type).isEqualTo("text/plain")
        assertThat(sent.getStringExtra(Intent.EXTRA_TEXT)).isEqualTo(app.state!!.result!!.shareText)
        pressBack()
        screen.onNodeWithText("Daily Challenge").assertIsSelected()
        screen.onNodeWithText("View Result").performScrollTo().performClick()
        screen.onNodeWithText("Share Result").assertExists()
    }

    @Test
    fun `a sprint runs down and says so`() {
        play("Time Attack")
        screen.onNodeWithTag("sprint").assertIsDisplayed()
        shadowOf(android.os.Looper.getMainLooper()).idleFor(java.time.Duration.ofSeconds(151))
        screen.waitUntil(5_000) { screen.onAllNodes(hasText("Time's up")).fetchSemanticsNodes().isNotEmpty() }
        screen.onNodeWithText("Beat your best").performScrollTo().performClick()
        assertThat(app.state!!.sprint!!.summary).isNull()
    }

    @Test
    fun `turning the phone keeps the game and the typed word`() {
        play("Quick Play")
        val puzzle = app.state!!.puzzle
        screen.onNodeWithTag("word").performTextInput("ab")
        screen.activityRule.scenario.recreate()
        screen.onNodeWithTag("word").assertIsDisplayed()
        screen.onNode(hasText("ab")).assertExists()
        assertThat(app.state!!.puzzle).isEqualTo(puzzle)
    }

    @Test
    fun `back leaves a game, then the app`() {
        play("Quick Play")
        pressBack()
        assertThat(app.screen).isEqualTo(Screen.Menu)
        screen.onNodeWithText("Play").assertExists()
        assertThat(screen.activity.onBackPressedDispatcher.hasEnabledCallbacks()).isFalse()
    }

    @Test
    fun `Help links to the privacy policy`() {
        openMenu()
        screen.onNodeWithContentDescription("Help").performClick()
        screen.onNodeWithText("Privacy policy").performScrollTo().performClick()
        assertThat(shadowOf(screen.activity).nextStartedActivity.dataString).isEqualTo("https://wordchains.uk/privacy")
    }
}
