package com.muchq.games.wordchains

/** A bundled word list, one word per line. */
fun parseWords(text: String): Set<String> =
    text.lineSequence().map { it.trim().lowercase() }.filter { it.isNotEmpty() }.toSet()
