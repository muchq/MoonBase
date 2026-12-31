package com.muchq.wordchains

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import androidx.activity.ComponentActivity
import androidx.compose.ui.graphics.asAndroidBitmap
import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.test.junit4.v2.createAndroidComposeRule
import androidx.compose.ui.test.onRoot
import com.muchq.games.wordchains.Difficulty
import com.muchq.wordchains.ui.WordChainsApp
import java.io.File
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import org.assertj.core.api.Assertions.assertThat
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.ParameterizedRobolectricTestRunner
import org.robolectric.ParameterizedRobolectricTestRunner.Parameters
import org.robolectric.RuntimeEnvironment
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

/** Draws every screen to build/screenshots, to look at. It fails only if one can't be drawn. */
@RunWith(ParameterizedRobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(application = android.app.Application::class)
class ScreenshotTest(private val look: String, private val qualifiers: String, private val fontScale: Float) {
    @get:Rule
    val screen = createAndroidComposeRule<ComponentActivity>()

    private fun capture(name: String) {
        val file = File("build/screenshots/$look/$name.png")
        file.parentFile!!.mkdirs()
        val image = screen.onRoot().captureToImage().asAndroidBitmap().copy(Bitmap.Config.ARGB_8888, true)
        image.setHasAlpha(false)
        file.outputStream().use { image.compress(Bitmap.CompressFormat.PNG, 100, it) }
        // Google Play takes no transparency in a screenshot.
        assertThat(BitmapFactory.decodeFile(file.path).hasAlpha()).isFalse()
    }

    @Test
    fun draw() {
        RuntimeEnvironment.setQualifiers(qualifiers)
        RuntimeEnvironment.setFontScale(fontScale)
        screen.activityRule.scenario.recreate()
        val phone = Phone(CoroutineScope(Dispatchers.Unconfined))
        val app = phone.app
        screen.activityRule.scenario.onActivity { activity ->
            activity.setContentView(
                androidx.compose.ui.platform.ComposeView(activity).apply { setContent { WordChainsApp(app) } },
            )
        }
        fun settle() {
            screen.waitForIdle()
            screen.mainClock.advanceTimeBy(1_000)
        }
        fun play(mode: Mode, difficulty: Difficulty = Difficulty.MEDIUM) = screen.runOnUiThread {
            app.menu()
            app.mode = mode
            app.difficulty = difficulty
            app.play()
        }

        play(Mode.QUICK_PLAY)
        screen.runOnUiThread { phone.enter("cord", "card") }
        capture("quick-play")
        screen.runOnUiThread { phone.enter("zzzz") }
        capture("refused-word")
        screen.runOnUiThread { phone.enter("ward", "warm") }
        settle()
        capture("result")
        play(Mode.TIME_ATTACK)
        screen.runOnUiThread { phone.solve() }
        capture("time-attack")
        phone.elapsed += 150.seconds
        settle()
        capture("time-attack-result")
        play(Mode.DAILY, Difficulty.EASY)
        screen.runOnUiThread { phone.solve() }
        settle()
        capture("daily-result")
        screen.runOnUiThread { app.menu() }
        capture("menu")
        screen.runOnUiThread { app.help() }
        capture("help")
    }

    companion object {
        /** The first is the shape Play accepts: no more than twice as tall as it is wide. */
        @JvmStatic
        @Parameters(name = "{0}")
        fun looks() = listOf(
            arrayOf<Any>("phone", "w360dp-h720dp-xxhdpi", 1f),
            arrayOf<Any>("dark", "w360dp-h720dp-night-xxhdpi", 1f),
            arrayOf<Any>("small-large-text", "w320dp-h568dp-xhdpi", 2f),
            arrayOf<Any>("large-text-and-keyboard", "w320dp-h300dp-xhdpi", 2f),
            arrayOf<Any>("tablet", "w1280dp-h800dp-land-mdpi", 1f),
        )
    }
}
