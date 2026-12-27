package com.muchq.games.wordchains

import java.io.DataInputStream
import org.assertj.core.api.Assertions.assertThat
import org.junit.jupiter.api.Test

class AndroidBytecodeTest {
    @Test
    fun `classes are compiled for Java 17`() {
        val classFile = DataInputStream(WordGraph::class.java.getResourceAsStream("WordGraph.class")!!)
        classFile.use {
            it.skipNBytes(6)
            assertThat(it.readUnsignedShort()).isEqualTo(61)
        }
    }
}
