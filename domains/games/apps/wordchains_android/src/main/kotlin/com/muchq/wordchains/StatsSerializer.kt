package com.muchq.wordchains

import androidx.datastore.core.CorruptionException
import androidx.datastore.core.Serializer
import com.muchq.games.wordchains.DailyChallenge
import com.muchq.games.wordchains.Difficulty
import com.muchq.games.wordchains.PuzzleResult
import com.muchq.games.wordchains.SoloStats
import com.muchq.games.wordchains.Sprint
import java.io.InputStream
import java.io.OutputStream
import java.time.DateTimeException
import java.time.LocalDate
import org.json.JSONArray
import org.json.JSONException
import org.json.JSONObject

/**
 * The saved stats, as JSON. A daily is keyed by day and word length, and a
 * sprint's best by word length and seconds, so a sprint of a new length starts
 * a new best.
 */
object StatsSerializer : Serializer<SoloStats> {
    override val defaultValue = SoloStats()

    override suspend fun readFrom(input: InputStream): SoloStats = try {
        decode(JSONObject(input.readBytes().decodeToString()))
    } catch (e: JSONException) {
        throw CorruptionException("not stats", e)
    } catch (e: DateTimeException) {
        throw CorruptionException("not a day", e)
    } catch (e: NoSuchElementException) {
        throw CorruptionException("not a difficulty", e)
    }

    override suspend fun writeTo(t: SoloStats, output: OutputStream) =
        output.write(encode(t).toString().encodeToByteArray())

    private fun encode(stats: SoloStats) = JSONObject()
        .put("puzzlesSolved", stats.puzzlesSolved)
        .put("optimalSolves", stats.optimalSolves)
        .put("bestStreak", stats.bestStreak)
        .put("totalScore", stats.totalScore)
        .put("daily", JSONObject(stats.dailyResults.entries.associate { (daily, result) ->
            daily.storageKey to JSONObject()
                .put("chain", JSONArray(result.chain))
                .put("optimalSteps", result.optimalSteps)
                .put("score", result.score)
        }))
        .put("sprints", JSONObject(stats.bestSprints.mapKeys { sprintKey(it.key) }))

    private fun decode(json: JSONObject): SoloStats {
        val daily = json.getJSONObject("daily")
        val sprints = json.getJSONObject("sprints")
        return SoloStats(
            puzzlesSolved = json.getInt("puzzlesSolved"),
            optimalSolves = json.getInt("optimalSolves"),
            bestStreak = json.getInt("bestStreak"),
            totalScore = json.getInt("totalScore"),
            dailyResults = daily.keys().asSequence().associate { key ->
                val challenge = DailyChallenge(
                    LocalDate.parse(key.substringBeforeLast('.')),
                    Difficulty.entries.first { "${it.letterCount}" == key.substringAfterLast('.') },
                )
                val result = daily.getJSONObject(key)
                val chain = result.getJSONArray("chain")
                challenge to PuzzleResult(
                    chain = List(chain.length()) { chain.getString(it) },
                    optimalSteps = result.getInt("optimalSteps"),
                    score = result.getInt("score"),
                    daily = challenge,
                )
            },
            bestSprints = Difficulty.entries.filter { sprints.has(sprintKey(it)) }
                .associateWith { sprints.getInt(sprintKey(it)) },
        )
    }

    private fun sprintKey(difficulty: Difficulty) =
        "${difficulty.letterCount}.${Sprint.length(difficulty).inWholeSeconds}"
}
