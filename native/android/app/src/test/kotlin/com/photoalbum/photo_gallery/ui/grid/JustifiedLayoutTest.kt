package com.photoalbum.photo_gallery.ui.grid

import com.photoalbum.photo_gallery.data.model.PhotoItem
import kotlin.math.min
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class JustifiedLayoutTest {
    private fun photo(
        name: String,
        ratio: Double = 1.0,
        dateTakenMs: Long? = null,
        video: Boolean = false,
    ) = PhotoItem(
        path = "/fixture/$name",
        name = name,
        album = "",
        sizeBytes = 1,
        modifiedAtMs = 1000,
        isVideo = video,
        dateTakenMs = dateTakenMs,
        aspectRatio = ratio,
    )

    @Test
    fun allZoomsKeepEqualRowHeightsAndNaturalTileRatios() {
        val photos = List(12) { index ->
            photo(
                "$index.mp4",
                ratio = if (index % 2 == 0) 1.5 else 0.5,
                video = true,
            )
        }
        for (width in listOf(400f, 1000f)) {
            var previousHeight = 0f
            for (zoom in ZoomLevels.MIN..ZoomLevels.MAX) {
                val height = ZoomLevels.rowHeightDp(zoom, width)
                assertTrue(height > previousHeight)
                previousHeight = height

                val rows = JustifiedLayout.buildRows(photos, width, height) { it.aspectRatio }
                assertTrue(rows.isNotEmpty())
                val available = width - JustifiedLayout.H_PADDING_DP * 2
                val wide = min(1.5 * height, available.toDouble()).toFloat()
                val narrow = min(0.5 * height, available.toDouble()).toFloat()
                for (row in rows) {
                    assertEquals("row height at zoom $zoom", height, row.heightDp, 0.001f)
                    assertTrue(row.items.isNotEmpty())
                    for (item in row.items) {
                        assertTrue(
                            "tile width at zoom $zoom: ${item.widthDp}",
                            kotlin.math.abs(item.widthDp - wide) < 0.001f ||
                                kotlin.math.abs(item.widthDp - narrow) < 0.001f,
                        )
                    }
                    val used = row.items.sumOf { it.widthDp.toDouble() } +
                        (row.items.size - 1) * JustifiedLayout.SPACING_DP
                    assertTrue("row overflows at zoom $zoom: $used > $available", used <= available + 0.01)
                }
                val placed = rows.sumOf { it.items.size }
                assertEquals(photos.size, placed)
            }
        }
    }

    @Test
    fun wrapsRowsWhenTheNextTileWouldOverflow() {
        val photos = List(7) { photo("$it.jpg", ratio = 1.0) }
        val rows = JustifiedLayout.buildRows(photos, 400f, 100f) { it.aspectRatio }

        // Available width 396; tiles are 100 wide with 2 spacing: 3 per row.
        assertEquals(listOf(3, 3, 1), rows.map { it.items.size })
        assertTrue(rows.all { it.heightDp == 100f })
    }

    @Test
    fun lastRowIsNotStretched() {
        val photos = listOf(photo("a.jpg", ratio = 1.0), photo("b.jpg", ratio = 1.0))
        val rows = JustifiedLayout.buildRows(photos, 400f, 120f) { it.aspectRatio }

        assertEquals(1, rows.size)
        assertEquals(120f, rows[0].heightDp, 0.001f)
        assertEquals(listOf(120f, 120f), rows[0].items.map { it.widthDp })
    }

    @Test
    fun veryWideImageIsCappedAtAvailableWidth() {
        val rows = JustifiedLayout.buildRows(listOf(photo("pano.jpg", ratio = 10.0)), 400f, 100f) { it.aspectRatio }

        assertEquals(1, rows.size)
        assertEquals(1, rows[0].items.size)
        assertEquals(396f, rows[0].items[0].widthDp, 0.001f)
    }

    @Test
    fun invalidRatiosFallBackToSquare() {
        val ratios = listOf(0.0, -2.0, Double.NaN, Double.POSITIVE_INFINITY)
        val photos = ratios.mapIndexed { i, r -> photo("$i.jpg", ratio = r) }
        val rows = JustifiedLayout.buildRows(photos, 400f, 100f) { it.aspectRatio }

        assertEquals(photos.size, rows.sumOf { it.items.size })
        assertTrue(rows.flatMap { it.items }.all { it.widthDp == 100f })
    }

    @Test
    fun emptyPhotosMakeNoRows() {
        assertTrue(JustifiedLayout.buildRows(emptyList(), 400f, 100f) { it.aspectRatio }.isEmpty())
    }

    @Test
    fun narrowWidthDoesNotCrash() {
        val rows = JustifiedLayout.buildRows(listOf(photo("a.jpg")), 0f, 100f) { it.aspectRatio }
        assertEquals(1, rows[0].items.size)
        assertEquals(1f, rows[0].items[0].widthDp, 0.001f)
    }

    @Test
    fun buildPlacesHeadersAndRowsInTimelineOrder() {
        val sections = listOf(
            DateSection("March 2024", listOf(photo("a.jpg"), photo("b.jpg"), photo("c.jpg"))),
            DateSection("February 2024", listOf(photo("d.jpg"))),
            DateSection("Empty", emptyList()),
        )
        val layout = JustifiedLayout.build(sections, 400f, 100f) { it.aspectRatio }

        assertEquals(listOf(0f, 148f, 296f), layout.sectionStartsDp)
        // Section 0: header (46) + row (102); section 1: header + row; section 2: header only.
        assertEquals(5, layout.entries.size)
        val first = layout.entries[0]
        assertTrue(first.isHeader)
        assertEquals(0f, first.startDp)
        assertEquals(46f, first.heightDp)

        val row = layout.entries[1]
        assertFalse(row.isHeader)
        assertEquals(0, row.rowIndex)
        assertEquals(46f, row.startDp)
        assertEquals(102f, row.heightDp)
        assertEquals(3, layout.rowsBySection[0][0].items.size)

        val secondHeader = layout.entries[2]
        assertTrue(secondHeader.isHeader)
        assertEquals(1, secondHeader.sectionIndex)
        assertEquals(148f, secondHeader.startDp)

        val secondRow = layout.entries[3]
        assertFalse(secondRow.isHeader)
        assertEquals(194f, secondRow.startDp)
        assertEquals(102f, secondRow.heightDp)

        val lastHeader = layout.entries[4]
        assertTrue(lastHeader.isHeader)
        assertEquals(296f, lastHeader.startDp)
        assertEquals(342f, layout.totalHeightDp)
    }

    @Test
    fun buildEmptySectionsHasNoEntries() {
        val layout = JustifiedLayout.build(emptyList(), 400f, 100f) { 1.0 }
        assertTrue(layout.entries.isEmpty())
        assertEquals(0f, layout.totalHeightDp)
    }
}
