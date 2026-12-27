package com.muchq.games.wordchains

import org.assertj.core.api.Assertions.assertThat
import org.junit.jupiter.api.Test

class WordListTest {
    @Test
    fun `a list is one lowercase word per line`() {
        assertThat(parseWords("cat\nDog\n\n  cot \r\n")).containsExactly("cat", "dog", "cot")
    }
}
