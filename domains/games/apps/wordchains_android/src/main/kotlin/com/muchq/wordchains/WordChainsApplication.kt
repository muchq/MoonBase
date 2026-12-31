package com.muchq.wordchains

import android.app.Application
import android.os.SystemClock
import androidx.datastore.core.DataStoreFactory
import androidx.datastore.core.handlers.ReplaceFileCorruptionHandler
import androidx.datastore.dataStoreFile
import com.muchq.games.wordchains.PuzzleGenerator
import com.muchq.games.wordchains.SoloStats
import com.muchq.games.wordchains.WordGraph
import com.muchq.games.wordchains.parseWords
import kotlin.time.Duration.Companion.milliseconds
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.MainScope
import kotlinx.coroutines.withContext

class WordChainsApplication : Application() {
    val wordChains by lazy {
        WordChains(
            scope = MainScope(),
            store = DataStoreFactory.create(
                serializer = StatsSerializer,
                corruptionHandler = ReplaceFileCorruptionHandler { SoloStats() },
                produceFile = { dataStoreFile("stats.json") },
            ),
            elapsed = { SystemClock.elapsedRealtime().milliseconds },
            loadPuzzles = {
                withContext(Dispatchers.Default) {
                    PuzzleGenerator(WordGraph(words("words.txt")), ends = words("common_words.txt"))
                }
            },
        )
    }

    private fun words(asset: String): Set<String> = parseWords(assets.open(asset).bufferedReader().use { it.readText() })
}
