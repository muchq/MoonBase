package com.muchq.games.wordchains

/**
 * Words joined when they differ in exactly one letter. Words and each word's
 * neighbors are in ascending order, as in the graph iOS ships, so both apps
 * find the same path.
 */
class WordGraph(words: Collection<String>) {
    val words: List<String> = words.distinct().sorted()

    private val neighbors: Map<String, List<String>> = run {
        // Two words are neighbors when blanking one letter leaves them alike.
        fun blanked(word: String) = word.indices.map { word.replaceRange(it, it + 1, "*") }
        val alike = this.words.flatMap { word -> blanked(word).map { it to word } }.groupBy({ it.first }, { it.second })
        this.words.associateWith { word -> blanked(word).flatMap(alike::getValue).filter { it != word }.sorted() }
    }

    operator fun contains(word: String): Boolean = word in neighbors

    fun neighbors(word: String): List<String> = neighbors[word].orEmpty()

    /** Breadth-first; null when no path avoids [avoiding]. */
    fun shortestPath(start: String, target: String, avoiding: Set<String> = emptySet()): List<String>? {
        if (start == target) return listOf(start)
        val cameFrom = mutableMapOf(start to start)
        val queue = ArrayDeque(listOf(start))
        while (queue.isNotEmpty()) {
            val word = queue.removeFirst()
            if (word == target) {
                return generateSequence(word) { cameFrom.getValue(it).takeIf { _ -> it != start } }
                    .toList().asReversed()
            }
            for (next in neighbors(word)) {
                if (next !in avoiding && cameFrom.putIfAbsent(next, word) == null) queue += next
            }
        }
        return null
    }
}
