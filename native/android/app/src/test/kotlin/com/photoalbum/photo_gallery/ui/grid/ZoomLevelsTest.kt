package com.photoalbum.photo_gallery.ui.grid

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class ZoomLevelsTest {
    @Test
    fun clampsOutOfRangeLevels() {
        assertEquals(0, ZoomLevels.clamp(-5))
        assertEquals(0, ZoomLevels.clamp(0))
        assertEquals(3, ZoomLevels.clamp(3))
        assertEquals(4, ZoomLevels.clamp(4))
        assertEquals(4, ZoomLevels.clamp(99))
        assertEquals(2, ZoomLevels.DEFAULT)
        assertEquals(0, ZoomLevels.MIN)
        assertEquals(4, ZoomLevels.MAX)
    }

    @Test
    fun rowHeightsMatchTheFiveLevelScaleForEachScreenWidth() {
        val phone = floatArrayOf(21f, 33.6f, 50.4f, 81.2f, 140f)
        val tablet = floatArrayOf(25.5f, 40.8f, 61.2f, 98.6f, 170f)
        val desktop = floatArrayOf(30f, 48f, 72f, 116f, 200f)
        for (zoom in 0..4) {
            assertEquals("phone $zoom", phone[zoom], ZoomLevels.rowHeightDp(zoom, 400f), 0.001f)
            assertEquals("tablet $zoom", tablet[zoom], ZoomLevels.rowHeightDp(zoom, 700f), 0.001f)
            assertEquals("desktop $zoom", desktop[zoom], ZoomLevels.rowHeightDp(zoom, 1000f), 0.001f)
        }
        // Width breakpoints: 599.9 uses the phone rule, 600 the tablet rule.
        assertEquals(21f, ZoomLevels.rowHeightDp(0, 599.9f), 0.01f)
        assertEquals(25.5f, ZoomLevels.rowHeightDp(0, 600f), 0.01f)
        assertEquals(30f, ZoomLevels.rowHeightDp(0, 900f), 0.01f)
    }

    @Test
    fun rowsGrowStrictlyAndTheTopStepIsClearlyLarger() {
        for (width in listOf(400f, 700f, 1000f)) {
            var previous = 0f
            for (zoom in ZoomLevels.MIN..ZoomLevels.MAX) {
                val height = ZoomLevels.rowHeightDp(zoom, width)
                assertTrue("zoom $zoom at width $width", height > previous)
                previous = height
            }
        }
        assertTrue(ZoomLevels.rowHeightDp(4, 1000f) / ZoomLevels.rowHeightDp(3, 1000f) > 1.5f)
        assertTrue(ZoomLevels.rowHeightDp(0, 1000f) / ZoomLevels.rowHeightDp(1, 1000f) < 0.7f)
    }
}
