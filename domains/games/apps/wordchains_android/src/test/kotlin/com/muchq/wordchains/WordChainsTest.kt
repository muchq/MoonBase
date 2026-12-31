package com.muchq.wordchains

import com.muchq.games.wordchains.Difficulty.EASY
import com.muchq.games.wordchains.Difficulty.MEDIUM
import com.muchq.games.wordchains.InputResult
import com.muchq.games.wordchains.SoloStats
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import org.assertj.core.api.Assertions.assertThat
import org.junit.Test

class WordChainsTest {
    private val phone = Phone(CoroutineScope(Dispatchers.Unconfined))
    private val app = phone.app

    private fun play(mode: Mode) {
        app.mode = mode
        app.play()
    }

    @Test
    fun `it opens on the menu with the saved stats`() {
        val opened = Phone(CoroutineScope(Dispatchers.Unconfined), FakeStore(SoloStats(puzzlesSolved = 7))).app
        assertThat(opened.screen).isEqualTo(Screen.Menu)
        assertThat(opened.stats.puzzlesSolved).isEqualTo(7)
    }

    @Test
    fun `Quick Play deals the chosen difficulty`() {
        app.difficulty = EASY
        play(Mode.QUICK_PLAY)
        assertThat(app.screen).isEqualTo(Screen.Playing)
        assertThat(app.state!!.puzzle.start).isEqualTo("cat")
        assertThat(app.state!!.daily).isNull()
    }

    @Test
    fun `submitting plays the word and empties the field, right or wrong`() {
        play(Mode.QUICK_PLAY)
        app.type("cord")
        assertThat(app.submit()).isEqualTo(InputResult.VALID)
        assertThat(app.state!!.chain).containsExactly("cold", "cord")
        assertThat(app.word).isEmpty()
        app.type("zzzz")
        assertThat(app.submit()).isEqualTo(InputResult.NOT_IN_DICTIONARY)
        assertThat(app.word).isEmpty()
        assertThat(app.state!!.feedback).isEqualTo("Not in dictionary")
    }

    @Test
    fun `an empty field submits nothing`() {
        play(Mode.QUICK_PLAY)
        app.type(" ")
        assertThat(app.submit()).isNull()
        assertThat(app.state!!.feedback).isEmpty()
    }

    @Test
    fun `typing clears the last word's message`() {
        play(Mode.QUICK_PLAY)
        phone.enter("zzzz")
        app.type("c")
        assertThat(app.word).isEqualTo("c")
        assertThat(app.state!!.feedback).isEmpty()
    }

    @Test
    fun `a hint fills the field without playing it`() {
        play(Mode.QUICK_PLAY)
        app.hint()
        assertThat(app.word).isEqualTo("cord")
        assertThat(app.state!!.chain).containsExactly("cold")
    }

    @Test
    fun `undo takes back the last word and empties the field`() {
        play(Mode.QUICK_PLAY)
        phone.enter("cord")
        app.type("ca")
        app.undo()
        assertThat(app.state!!.chain).containsExactly("cold")
        assertThat(app.word).isEmpty()
    }

    @Test
    fun `a solve is shown and saved`() {
        play(Mode.QUICK_PLAY)
        phone.solve()
        assertThat(app.state!!.isSolved).isTrue()
        assertThat(app.stats.puzzlesSolved).isEqualTo(1)
        assertThat(phone.store.saved.value).isEqualTo(app.stats)
    }

    @Test
    fun `a new game starts with an empty field`() {
        play(Mode.QUICK_PLAY)
        app.type("co")
        app.menu()
        assertThat(app.screen).isEqualTo(Screen.Menu)
        app.play()
        assertThat(app.word).isEmpty()
    }

    @Test
    fun `a solved daily shows its result instead of playing again`() {
        play(Mode.DAILY)
        assertThat(app.solvedToday).isNull()
        phone.solve()
        val result = app.state!!.result!!
        app.menu()
        assertThat(app.solvedToday).isEqualTo(result)
        app.play()
        assertThat(app.screen).isEqualTo(Screen.Solved(result))
    }

    @Test
    fun `a solved daily doesn't stop the other modes`() {
        play(Mode.DAILY)
        phone.solve()
        app.menu()
        play(Mode.QUICK_PLAY)
        assertThat(app.screen).isEqualTo(Screen.Playing)
        assertThat(app.state!!.daily).isNull()
    }

    @Test
    fun `a solved daily belongs to its difficulty`() {
        play(Mode.DAILY)
        phone.solve()
        app.menu()
        app.difficulty = EASY
        assertThat(app.solvedToday).isNull()
        app.play()
        assertThat(app.screen).isEqualTo(Screen.Playing)
        assertThat(app.state!!.puzzle.difficulty).isEqualTo(EASY)
    }

    @Test
    fun `a new day brings a new daily`() {
        play(Mode.DAILY)
        phone.solve()
        app.menu()
        phone.today = phone.today.plusDays(1)
        app.refreshDay()
        assertThat(app.solvedToday).isNull()
    }

    @Test
    fun `going back to the menu after midnight brings a new daily`() {
        play(Mode.DAILY)
        phone.solve()
        phone.today = phone.today.plusDays(1)
        app.menu()
        assertThat(app.solvedToday).isNull()
    }

    @Test
    fun `a solve that can't be saved still counts, and the next save has it`() {
        phone.store.isFull = true
        play(Mode.QUICK_PLAY)
        phone.solve()
        assertThat(app.stats.puzzlesSolved).isEqualTo(1)
        phone.store.isFull = false
        app.play()
        phone.solve()
        assertThat(phone.store.saved.value.puzzlesSolved).isEqualTo(2)
    }

    @Test
    fun `playing just after midnight plays the new day, though the menu hasn't noticed`() {
        play(Mode.DAILY)
        phone.solve()
        app.menu()
        phone.today = phone.today.plusDays(1)
        app.play()
        assertThat(app.screen).isEqualTo(Screen.Playing)
        assertThat(app.state!!.daily!!.day).isEqualTo(phone.today)
        app.menu()
        assertThat(app.solvedToday).isNull()
    }

    @Test
    fun `a sprint moves with the clock, ends, and saves its best`() {
        play(Mode.TIME_ATTACK)
        assertThat(app.difficulty).isEqualTo(MEDIUM)
        phone.solve()
        phone.elapsed += 1.seconds
        app.tick()
        assertThat(app.state!!.isSolved).isFalse()
        assertThat(app.state!!.sprint!!.secondsLeft).isEqualTo(149)
        phone.elapsed += 149.seconds
        app.tick()
        assertThat(app.state!!.sprint!!.summary!!.isNewBest).isTrue()
        assertThat(phone.store.saved.value.bestSprint(MEDIUM)).isEqualTo(150)
    }

    @Test
    fun `a skip empties the field`() {
        play(Mode.TIME_ATTACK)
        app.type("co")
        app.skip()
        assertThat(app.state!!.sprint!!.skips).isEqualTo(1)
        assertThat(app.word).isEmpty()
    }

    @Test
    fun `a refused skip leaves the field alone`() {
        play(Mode.TIME_ATTACK)
        repeat(2) { app.skip() }
        app.type("co")
        app.skip()
        assertThat(app.word).isEqualTo("co")
    }

    @Test
    fun `a daily solved the long way has a best path`() {
        app.difficulty = MEDIUM
        play(Mode.DAILY)
        val detour = listOf("cold", "cord", "card", "ward", "word", "worm", "warm")
        val chain = if (app.state!!.puzzle.start == "cold") detour else detour.reversed()
        phone.enter(*chain.drop(1).toTypedArray())
        val result = app.state!!.result!!
        assertThat(result.chain).isEqualTo(chain)
        val best = app.bestPath(result)!!
        assertThat(best).hasSize(5).startsWith(chain.first()).endsWith(chain.last())
    }

    @Test
    fun `help goes back to the menu`() {
        app.help()
        assertThat(app.screen).isEqualTo(Screen.Help)
        app.menu()
        assertThat(app.screen).isEqualTo(Screen.Menu)
    }
}
