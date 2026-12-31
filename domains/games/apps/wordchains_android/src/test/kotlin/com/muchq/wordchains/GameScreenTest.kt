package com.muchq.wordchains

import androidx.activity.ComponentActivity
import androidx.compose.ui.test.junit4.v2.createAndroidComposeRule
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import com.muchq.wordchains.ui.WordChainsApp
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** The game screen on a [Phone], whose every medium puzzle is the same one. */
@RunWith(RobolectricTestRunner::class)
@Config(application = android.app.Application::class, qualifiers = "w360dp-h720dp-xxhdpi")
class GameScreenTest {
    @get:Rule
    val screen = createAndroidComposeRule<ComponentActivity>()
    private val phone = Phone(CoroutineScope(Dispatchers.Unconfined))

    @Before
    fun open() = screen.setContent { WordChainsApp(phone.app) }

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
        play(Mode.QUICK_PLAY)
        solve()
        screen.onNodeWithText("Optimal!").assertDoesNotExist()
        screen.mainClock.advanceTimeBy(600)
        screen.onNodeWithText("Optimal!").assertExists()
    }

    @Test
    fun `the same puzzle dealt again starts afresh`() {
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
        play(Mode.QUICK_PLAY)
        solve()
        screen.mainClock.advanceTimeBy(600)
        play(Mode.TIME_ATTACK)
        solve()
        screen.onNodeWithText("Solved! +150").assertExists()
    }
}
