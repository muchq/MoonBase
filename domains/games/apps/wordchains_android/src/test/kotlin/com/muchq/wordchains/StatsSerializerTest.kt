package com.muchq.wordchains

import androidx.datastore.core.CorruptionException
import com.muchq.games.wordchains.DailyChallenge
import com.muchq.games.wordchains.Difficulty.EASY
import com.muchq.games.wordchains.Difficulty.HARD
import com.muchq.games.wordchains.PuzzleResult
import com.muchq.games.wordchains.SoloStats
import java.io.ByteArrayOutputStream
import java.time.LocalDate
import kotlinx.coroutines.runBlocking
import org.assertj.core.api.Assertions.assertThat
import org.assertj.core.api.Assertions.assertThatThrownBy
import org.json.JSONObject
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner

@RunWith(RobolectricTestRunner::class)
class StatsSerializerTest {
    private val daily = DailyChallenge(LocalDate.of(2027, 1, 9), EASY)
    private val stats = SoloStats(
        puzzlesSolved = 7,
        optimalSolves = 3,
        bestStreak = 4,
        totalScore = 890,
        dailyResults = mapOf(daily to PuzzleResult(listOf("cat", "cot", "dot", "dog"), 3, 150, daily)),
        bestSprints = mapOf(EASY to 300, HARD to 150),
    )

    // Phones hold files like this one. An app that can't read it loses the player's stats.
    private val saved = """
        {
          "puzzlesSolved": 7, "optimalSolves": 3, "bestStreak": 4, "totalScore": 890,
          "daily": {"2027-01-09.3": {"chain": ["cat", "cot", "dot", "dog"], "optimalSteps": 3, "score": 150}},
          "sprints": {"3.120": 300, "5.210": 150}
        }
    """

    private fun read(text: String) = runBlocking { StatsSerializer.readFrom(text.byteInputStream()) }

    private fun write(stats: SoloStats) =
        ByteArrayOutputStream().also { runBlocking { StatsSerializer.writeTo(stats, it) } }.toString()

    @Test
    fun `reads the saved format`() {
        assertThat(read(saved)).isEqualTo(stats)
    }

    @Test
    fun `writes the saved format`() {
        assertThat(JSONObject(write(stats)).toString()).isEqualTo(JSONObject(saved).toString())
        assertThat(read(write(stats))).isEqualTo(stats)
    }

    @Test
    fun `a best from a sprint of another length is not a best`() {
        assertThat(read(saved.replace("3.120", "3.90")).bestSprints).isEqualTo(mapOf(HARD to 150))
    }

    @Test
    fun `an unreadable file is corrupt, not a crash`() {
        listOf("", "{", "{}", saved.replace("2027-01-09", "someday"), saved.replace("-09.3", "-09.9")).forEach {
            assertThatThrownBy { read(it) }.describedAs(it).isInstanceOf(CorruptionException::class.java)
        }
    }
}
