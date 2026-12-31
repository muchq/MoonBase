package com.muchq.wordchains

import android.graphics.BitmapFactory
import java.io.File
import org.assertj.core.api.Assertions.assertThat
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.GraphicsMode

/** Google Play's limits on what store/ holds. */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
class StoreListingTest {
    private fun text(name: String) = File("store/$name.txt").readText().trimEnd()

    private fun size(name: String) = BitmapFactory.decodeFile("store/$name.png").let { it.width to it.height }

    @Test
    fun `the listing fits`() {
        assertThat(text("title")).isNotEmpty().hasSizeLessThanOrEqualTo(30)
        assertThat(text("short-description")).isNotEmpty().hasSizeLessThanOrEqualTo(80)
        assertThat(text("full-description")).isNotEmpty().hasSizeLessThanOrEqualTo(4000)
        assertThat(size("icon")).isEqualTo(512 to 512)
        assertThat(size("feature-graphic")).isEqualTo(1024 to 500)
        assertThat(BitmapFactory.decodeFile("store/feature-graphic.png").hasAlpha()).isFalse()
    }
}
