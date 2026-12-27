package com.muchq.games.wordchains

import java.nio.file.Files
import java.nio.file.Path

/** The iOS PuzzleGeneratorTests ring: every pair joined within a few steps. */
val RING = WordGraph(listOf("bat", "cat", "cot", "cog", "dog", "dot", "hot", "hat"))

/** A data file, by the name BUILD.bazel gives it. */
fun fixture(name: String): String = Files.readString(Path.of(System.getenv(name)))

fun rows(name: String): List<List<String>> =
    fixture(name).lines().filter { it.isNotEmpty() && !it.startsWith("#") }.map { it.split("\t") }
