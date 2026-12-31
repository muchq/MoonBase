package com.muchq.wordchains

import androidx.datastore.core.DataStore
import com.muchq.games.wordchains.PuzzleGenerator
import com.muchq.games.wordchains.SoloStats
import com.muchq.games.wordchains.WordGraph
import java.io.IOException
import java.time.LocalDate
import kotlin.random.Random
import kotlin.time.Duration
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.emitAll
import kotlinx.coroutines.flow.flow

/** Stats kept in memory, as if on the phone. */
class FakeStore(saved: SoloStats = SoloStats(), var isUnreadable: Boolean = false) : DataStore<SoloStats> {
    val saved = MutableStateFlow(saved)
    override val data = flow {
        if (isUnreadable) throw IOException("read failed")
        emitAll(this@FakeStore.saved)
    }
    var isFull = false

    override suspend fun updateData(transform: suspend (t: SoloStats) -> SoloStats): SoloStats {
        if (isFull) throw IOException("no space left")
        return transform(saved.value).also { saved.value = it }
    }
}

/** Picks the first of two words, then the second, so a random puzzle always starts at the first. */
private class InTurn : Random() {
    private var picks = 0

    override fun nextBits(bitCount: Int): Int = error("PuzzleGenerator picks with nextInt")

    override fun nextInt(until: Int): Int = picks++ % 2
}

/** The app with a clock to move by hand. Quick Play and Time Attack always deal COLD to WARM, or CAT to DOG. */
class Phone(scope: CoroutineScope, val store: FakeStore = FakeStore()) {
    var elapsed: Duration = 1000.seconds
    var today: LocalDate = LocalDate.of(2027, 1, 9)
    val app = WordChains(scope, store, elapsed = { elapsed }, now = { today }) {
        PuzzleGenerator(
            WordGraph(
                listOf("cat", "cot", "cog", "dog", "dot", "cold", "cord", "card", "ward", "warm", "word", "worm"),
            ),
            ends = setOf("cat", "dog", "cold", "warm"),
            random = InTurn(),
        )
    }

    fun enter(vararg words: String) = words.forEach {
        app.type(it)
        app.submit()
    }

    /** Solves the puzzle in play by a shortest path. */
    fun solve() {
        val start = app.state!!.chain.last()
        val shortest = when (start) {
            "cat" -> listOf("cot", "dot", "dog")
            "dog" -> listOf("dot", "cot", "cat")
            "cold" -> listOf("cord", "card", "ward", "warm")
            else -> listOf("ward", "card", "cord", "cold")
        }
        enter(*shortest.toTypedArray())
    }
}
