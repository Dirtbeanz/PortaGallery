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
        assertEquals(3, ZoomLevels.clamp(99))
        assertEquals(1, ZoomLevels.DEFAULT)
    }

    @Test
    fun rowHeightsMatchFlutterForEachScreenWidth() {
        val phone = floatArrayOf(39.2f, 50.4f, 78.4f, 119.0f)
        val tablet = floatArrayOf(47.6f, 61.2f, 95.2f, 144.5f)
        val desktop = floatArrayOf(56f, 72f, 112f, 170f)
        for (zoom in 0..3) {
            assertEquals("phone $zoom", phone[zoom], ZoomLevels.rowHeightDp(zoom, 400f), 0.001f)
            assertEquals("tablet $zoom", tablet[zoom], ZoomLevels.rowHeightDp(zoom, 700f), 0.001f)
            assertEquals("desktop $zoom", desktop[zoom], ZoomLevels.rowHeightDp(zoom, 1000f), 0.001f)
        }
        // Width breakpoints: 599.9 uses the phone rule, 600 the tablet rule.
        assertEquals(39.2f, ZoomLevels.rowHeightDp(0, 599.9f), 0.01f)
        assertEquals(47.6f, ZoomLevels.rowHeightDp(0, 600f), 0.01f)
        assertEquals(56f, ZoomLevels.rowHeightDp(0, 900f), 0.01f)
    }

    @Test
    fun rowsGrowStrictlyFromZoomedOutToZoomedIn() {
        for (width in listOf(400f, 1000f)) {
            var previous = 0f
            for (zoom in 0..3) {
                val height = ZoomLevels.rowHeightDp(zoom, width)
                assertTrue("zoom $zoom at width $width", height > previous)
                previous = height
            }
        }
    }
}
