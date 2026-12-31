package com.muchq.wordchains

import android.app.Application
import androidx.datastore.dataStoreFile
import androidx.test.core.app.ApplicationProvider
import com.muchq.games.wordchains.Difficulty
import com.muchq.games.wordchains.SoloStats
import java.io.ByteArrayOutputStream
import kotlinx.coroutines.runBlocking
import org.assertj.core.api.Assertions.assertThat
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf

/** The real file, as the app opens and saves it. */
@RunWith(RobolectricTestRunner::class)
class SavedStatsTest {
    private val phone = ApplicationProvider.getApplicationContext<Application>() as WordChainsApplication
    private val file = phone.dataStoreFile("stats.json")
    private val saved = SoloStats(puzzlesSolved = 7, bestSprints = mapOf(Difficulty.EASY to 300))

    private fun save(bytes: ByteArray) {
        file.parentFile!!.mkdirs()
        file.writeBytes(bytes)
    }

    private fun savedBytes() =
        ByteArrayOutputStream().also { runBlocking { StatsSerializer.writeTo(saved, it) } }.toByteArray()

    private fun waitFor(what: String, done: () -> Boolean) {
        val deadline = System.nanoTime() + 30_000_000_000
        while (!done()) {
            check(System.nanoTime() < deadline) { "no $what" }
            shadowOf(phone.mainLooper).idle()
            Thread.sleep(10)
        }
    }

    private fun open() = phone.wordChains.also { waitFor("menu") { it.screen == Screen.Menu } }

    @Test
    fun `saved stats are there when the app opens`() {
        save(savedBytes())
        assertThat(open().stats).isEqualTo(saved)
    }

    @Test
    fun `a file that can't be read starts the stats over`() {
        save("{".toByteArray())
        assertThat(open().stats).isEqualTo(SoloStats())
    }

    @Test
    fun `a disk error keeps the file, and trying again reads it`() {
        file.mkdirs() // Opening a folder as a file fails as a bad disk does.
        val app = phone.wordChains
        waitFor("error") { app.screen == Screen.Unreadable }
        file.delete()
        save(savedBytes())
        app.load()
        waitFor("menu") { app.screen == Screen.Menu }
        assertThat(app.stats).isEqualTo(saved)
    }

    @Test
    fun `a solve reaches the file`() {
        val app = open()
        app.play()
        while (!app.state!!.isSolved) {
            app.hint()
            app.submit()
        }
        waitFor("saved solve") {
            file.exists() && runBlocking { file.inputStream().use { StatsSerializer.readFrom(it) } } == app.stats
        }
        assertThat(app.stats.puzzlesSolved).isEqualTo(1)
    }
}
