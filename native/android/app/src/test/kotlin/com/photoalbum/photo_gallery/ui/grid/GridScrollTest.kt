package com.photoalbum.photo_gallery.ui.grid

import com.photoalbum.photo_gallery.data.model.PhotoItem
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class GridScrollTest {
    private fun photo(name: String, ratio: Double = 1.0) = PhotoItem(
        path = "/fixture/$name",
        name = name,
        album = "",
        sizeBytes = 1,
        modifiedAtMs = 1000,
        isVideo = false,
        aspectRatio = ratio,
    )

    private fun sections(count: Int, photosPerSection: Int = 1): List<DateSection> =
        List(count) { s ->
            DateSection(
                "Day $s",
                List(photosPerSection) { i -> photo("$s-$i.jpg") },
            )
        }

    @Test
    fun indicatorPicksSectionAtViewportCenter() {
        val secs = sections(100)
        val layout = JustifiedLayout.build(secs, 400f, 200f) { it.aspectRatio }
        // Each section: header 46 + row 200 + spacing 2 = 248.
        assertEquals(248f, layout.sectionStartsDp[1], 0.001f)

        // Center of viewport at offset 0 with a 100-high viewport is 50:
        // inside section 0's row (46..248).
        assertEquals(0, DateIndicator.activeSectionIndex(layout, 0f, 100f))
        // Section 1's header starts at 248. A 500-high viewport has center 250.
        assertEquals(1, DateIndicator.activeSectionIndex(layout, 0f, 500f))
        assertEquals("Day 1", DateIndicator.activeLabel(layout, secs, 0f, 500f))
        // Scrolled so the viewport center falls on section 10's header at 2480.
        assertEquals(10, DateIndicator.activeSectionIndex(layout, 2480f - 150f, 300f))
        // Past the end clamps to the last section.
        assertEquals(99, DateIndicator.activeSectionIndex(layout, 1_000_000f, 300f))
    }

    @Test
    fun indicatorIsNullForEmptyLayout() {
        val layout = JustifiedLayout.build(emptyList(), 400f, 100f) { 1.0 }
        assertNull(DateIndicator.activeSectionIndex(layout, 0f, 800f))
        assertNull(DateIndicator.activeLabel(layout, emptyList(), 0f, 800f))
    }

    @Test
    fun indicatorHandlesRowEntries() {
        val secs = sections(2)
        val layout = JustifiedLayout.build(secs, 400f, 100f) { it.aspectRatio }
        // Entries: s0 header 0..46, s0 row 46..148, s1 header 148..194, s1 row 194..296.
        assertEquals(0, DateIndicator.activeSectionIndex(layout, 0f, 0f))
        assertEquals(0, DateIndicator.activeSectionIndex(layout, -100f, 0f))
        assertEquals(0, DateIndicator.activeSectionIndex(layout, 100f, 0f)) // s0 row (46..148)
        assertEquals(1, DateIndicator.activeSectionIndex(layout, 150f, 0f)) // s1 header
        assertEquals(1, DateIndicator.activeSectionIndex(layout, 200f, 0f)) // s1 row
    }

    @Test
    fun zoomAnchorKeepsTimelineRegionVisible() {
        val secs = sections(100)
        val zoomedIn = JustifiedLayout.build(secs, 400f, 200f) { it.aspectRatio }
        // Scroll so section 50 is the anchored region (port of zoom_anchor_test).
        val scroll = 50 * (46 + 200 + 2) + 150f
        val anchor = GridAnchor.capture(zoomedIn, secs, scroll)

        assertTrue(anchor != null)
        assertEquals("/fixture/50-0.jpg", anchor!!.path)
        assertTrue(anchor.fraction > 0f && anchor.fraction < 1f)

        val zoomedOut = JustifiedLayout.build(secs, 400f, 80f) { it.aspectRatio }
        val restored = GridAnchor.restoreOffset(zoomedOut, secs, anchor)!!
        val section50Start = zoomedOut.sectionStartsDp[50]
        assertTrue("restored $restored should be near section 50 start $section50Start", restored > section50Start + 46f)
        assertTrue(restored < section50Start + 46f + 80f)

        val activeAfterZoom = DateIndicator.activeSectionIndex(zoomedOut, restored, 800f)!!
        assertTrue("active section after zoom: $activeAfterZoom", activeAfterZoom in 48..58)

        val target = GridAnchor.restoreTarget(zoomedOut, secs, anchor)!!
        assertEquals(zoomedOut.entries[target.entryIndex].rowIndex, 0)
        assertEquals(50, zoomedOut.entries[target.entryIndex].sectionIndex)
        assertEquals(zoomedOut.entries[target.entryIndex].startDp + target.offsetDp, restored, 0.001f)
    }

    @Test
    fun anchorOnHeaderUsesFirstPhotoOfSection() {
        val secs = sections(5)
        val layout = JustifiedLayout.build(secs, 400f, 100f) { it.aspectRatio }
        val anchor = GridAnchor.capture(layout, secs, 150f)!! // s1 header starts at 148
        assertEquals("/fixture/1-0.jpg", anchor.path)
        assertEquals(10f / 46f, anchor.fraction, 0.001f)
    }

    @Test
    fun anchorReturnsNullWhenNothingMatches() {
        val secs = sections(2)
        val layout = JustifiedLayout.build(secs, 400f, 100f) { it.aspectRatio }
        assertNull(GridAnchor.capture(layout, emptyList(), 0f))
        assertNull(GridAnchor.restoreOffset(layout, secs, ZoomAnchor("/missing.jpg", 0f)))
        assertNull(GridAnchor.restoreTarget(layout, secs, ZoomAnchor("/missing.jpg", 0f)))
    }

    @Test
    fun anchorWorksWithMultipleRowsPerSection() {
        val secs = listOf(
            DateSection("Day 0", List(7) { i -> photo("a$i.jpg") }),
        )
        val layout = JustifiedLayout.build(secs, 400f, 100f) { it.aspectRatio }
        assertEquals(3, layout.rowsBySection[0].size) // 3 + 3 + 1
        // Row 2 starts after header 46 + row 102 + row 102 = 250.
        val anchor = GridAnchor.capture(layout, secs, 250f + 30f)!!
        assertEquals("/fixture/a6.jpg", anchor.path)

        val wider = JustifiedLayout.build(secs, 800f, 100f) { it.aspectRatio }
        assertEquals(1, wider.rowsBySection[0].size) // all 7 fit in one row
        val restored = GridAnchor.restoreOffset(wider, secs, anchor)!!
        assertEquals(wider.sectionStartsDp[0] + 46f + anchor.fraction * 100f - 8f, restored, 0.01f)
        val target = GridAnchor.restoreTarget(wider, secs, anchor)!!
        assertEquals(1, target.entryIndex) // the single row entry after the header
        assertEquals(anchor.fraction * 100f - 8f, target.offsetDp, 0.01f)
    }

    @Test
    fun anchorFallsBackToNextPhotoWhenAnchorIsDeleted() {
        val secs = sections(5, photosPerSection = 2)
        val layout = JustifiedLayout.build(secs, 400f, 100f) { it.aspectRatio }
        val anchor = GridAnchor.capture(layout, secs, layout.sectionStartsDp[1] + 46f + 20f)!!
        assertEquals("/fixture/1-0.jpg", anchor.path)
        assertEquals("/fixture/1-1.jpg", anchor.fallbackPaths.first())

        // Delete only the anchor. Restore must land on the next photo in the row.
        val withoutAnchor = secs.map { sec ->
            sec.copy(photos = sec.photos.filterNot { it.path == anchor.path })
        }
        val newLayout = JustifiedLayout.build(withoutAnchor, 400f, 100f) { it.aspectRatio }
        val restored = GridAnchor.restoreOffset(newLayout, withoutAnchor, anchor)
        assertTrue(restored != null)
        assertEquals(newLayout.sectionStartsDp[1] + 46f - 8f, restored!!, 0.01f)

        // Delete the anchor and its first fallback. The next surviving photo is used.
        val withoutTwo = withoutAnchor.map { sec ->
            sec.copy(photos = sec.photos.filterNot { it.path == "/fixture/1-1.jpg" })
        }
        val laterLayout = JustifiedLayout.build(withoutTwo, 400f, 100f) { it.aspectRatio }
        val laterRestored = GridAnchor.restoreOffset(laterLayout, withoutTwo, anchor)
        assertTrue(laterRestored != null)
        assertEquals(laterLayout.sectionStartsDp[2] + 46f - 8f, laterRestored!!, 0.01f)
        assertEquals(2, DateIndicator.activeSectionIndex(laterLayout, laterRestored, 0f))
    }

    @Test
    fun anchorRoundTripsAtTopHeaderAndRowWhenZooming() {
        val secs = sections(5)
        val layout = JustifiedLayout.build(secs, 400f, 100f) { it.aspectRatio }
        val top = GridAnchor.capture(layout, secs, 0f)!!
        assertTrue(top.inHeader)
        assertEquals("/fixture/0-0.jpg", top.path)
        assertEquals(0f, GridAnchor.restoreOffset(layout, secs, top)!!, 0.01f)

        val header = GridAnchor.capture(layout, secs, 20f)!!
        assertTrue(header.inHeader)
        assertEquals(20f, GridAnchor.restoreOffset(layout, secs, header)!!, 0.01f)
        val zoomed = JustifiedLayout.build(secs, 400f, 200f) { it.aspectRatio }
        assertEquals(20f, GridAnchor.restoreOffset(zoomed, secs, header)!!, 0.01f)

        val row = GridAnchor.capture(layout, secs, 60f)!!
        assertFalse(row.inHeader)
        assertEquals(60f, GridAnchor.restoreOffset(layout, secs, row)!!, 0.01f)
        // Row 0 starts at 46 and is 100 high; 8 below scroll 60 is 22 px into it.
        val expectedZoom = 46f + 0.22f * 200f - 8f
        assertEquals(expectedZoom, GridAnchor.restoreOffset(zoomed, secs, row)!!, 0.01f)
    }

    @Test
    fun anchorLargeDeleteUsesSectionPhotoFallback() {
        val secs = listOf(DateSection("Day 0", List(100) { i -> photo("p$i.jpg") }))
        val layout = JustifiedLayout.build(secs, 800f, 100f) { it.aspectRatio }
        // 7 square tiles per row. Row 2 starts at 46 + 2 * 102 = 250.
        val anchor = GridAnchor.capture(layout, secs, 250f + 30f)!!
        assertEquals("/fixture/p14.jpg", anchor.path)
        assertEquals(14, anchor.fallbackPhotoIndex)
        assertEquals(32, anchor.fallbackPaths.size)
        val removed = secs.map { sec ->
            sec.copy(photos = sec.photos.filterIndexed { index, _ -> index !in 14..46 })
        }
        val rebuilt = JustifiedLayout.build(removed, 800f, 100f) { it.aspectRatio }
        val restored = GridAnchor.restoreOffset(rebuilt, removed, anchor)!!
        // 14 photos remain before the deleted block, so row 2 still holds its successor.
        assertEquals(46f + 2f * 102f - 8f, restored, 0.01f)
    }
}
