package com.muchq.games.wordchains

import com.fasterxml.jackson.databind.ObjectMapper
import org.assertj.core.api.Assertions.assertThat
import org.junit.jupiter.api.Test

class WordGraphTest {
    private val graph = WordGraph(listOf("cat", "cot", "cog", "dog", "cag"))

    // Equal neighbors in equal order: breadth-first search finds the same paths.
    @Test
    fun `the shipped words make the graph iOS ships`() {
        val ios = ObjectMapper().readTree(fixture("IOS_GRAPH"))
        val nodes = ios["nodes"].map { it.asText() }
        val neighbors = nodes.zip(ios["edges"]).associate { (word, edges) ->
            word to edges.map { nodes[it.asInt()] }
        }

        val android = WordGraph(parseWords(fixture("RACE_WORDS")))

        assertThat(android.words).hasSizeGreaterThan(1000).isEqualTo(nodes)
        assertThat(android.words.associateWith(android::neighbors)).isEqualTo(neighbors)
    }

    @Test
    fun `words are sorted and distinct whatever order they arrive in`() {
        assertThat(WordGraph(listOf("cot", "cat", "cot")).words).containsExactly("cat", "cot")
    }

    @Test
    fun `neighbors differ in exactly one letter and keep their length`() {
        val graph = WordGraph(listOf("cat", "cot", "dog", "cats", "at", "bat"))
        assertThat(graph.neighbors("cat")).containsExactly("bat", "cot")
        assertThat(graph.neighbors("dog")).isEmpty()
        assertThat(graph.neighbors("fox")).isEmpty()
    }

    @Test
    fun `contains only its own words`() {
        assertThat("cat" in graph).isTrue()
        assertThat("fox" in graph).isFalse()
    }

    @Test
    fun `a word's path to itself is that word`() {
        assertThat(graph.shortestPath("cat", "cat")).containsExactly("cat")
    }

    @Test
    fun `the shortest path takes the first neighbor in word order`() {
        assertThat(graph.shortestPath("cat", "dog")).containsExactly("cat", "cag", "cog", "dog")
    }

    @Test
    fun `the shortest path goes around avoided words`() {
        assertThat(graph.shortestPath("cat", "dog", avoiding = setOf("cag", "fox")))
            .containsExactly("cat", "cot", "cog", "dog")
        assertThat(graph.shortestPath("cat", "dog", avoiding = setOf("cog"))).isNull()
    }

    @Test
    fun `there is no path between unconnected, unequal or unknown words`() {
        assertThat(WordGraph(listOf("cat", "cot", "dog")).shortestPath("cat", "dog")).isNull()
        assertThat(WordGraph(listOf("cat", "cot", "cots")).shortestPath("cat", "cots")).isNull()
        assertThat(graph.shortestPath("cat", "fox")).isNull()
        assertThat(graph.shortestPath("fox", "cat")).isNull()
    }
}
