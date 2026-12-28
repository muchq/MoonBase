package com.muchq.games.wordchains

import java.nio.file.Files
import java.nio.file.Path
import kotlin.random.Random

/** The iOS PuzzleGeneratorTests ring: every pair joined within a few steps. */
val RING = WordGraph(listOf("bat", "cat", "cot", "cog", "dog", "dot", "hot", "hat"))

/** A data file, by the name BUILD.bazel gives it. */
fun fixture(name: String): String = Files.readString(Path.of(System.getenv(name)))

fun rows(name: String): List<List<String>> =
    fixture(name).lines().filter { it.isNotEmpty() && !it.startsWith("#") }.map { it.split("\t") }

/** Picks a two-word list's first word, then its second, so every random puzzle is the same. */
class CatToDog : Random() {
    private var picks = 0

    /** Once set, every pick is the first word: no puzzle can be dealt. */
    var isStuck = false

    override fun nextBits(bitCount: Int): Int = error("PuzzleGenerator picks with nextInt")

    override fun nextInt(until: Int): Int = if (isStuck) 0 else picks++ % 2
}

/** Plays a shortest chain from here to the target. */
fun Game.solve() {
    while (!state!!.isComplete) {
        val (puzzle, chain) = state!!
        val next = generator.graph.shortestPath(chain.last(), puzzle.target)!![1]
        val result = submit(next)
        check(result == InputResult.VALID || result == InputResult.REACHED_TARGET) { "$next: $result" }
    }
}
