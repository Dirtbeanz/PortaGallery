package com.photoalbum.photo_gallery.ui.grid

import com.photoalbum.photo_gallery.data.model.PhotoItem
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class VisibleItemsPlannerTest {
    private fun largeSections(): List<DateSection> =
        List(2000) { section ->
            DateSection(
                "Day $section",
                List(9) { index ->
                    PhotoItem(
                        path = "/fixture/$section/$index.mp4",
                        name = "$index.mp4",
                        album = "",
                        sizeBytes = 1,
                        modifiedAtMs = 1_700_000_000_000L - section * 86_400_000L,
                        isVideo = true,
                        aspectRatio = 1.0,
                    )
                },
            )
        }

    @Test
    fun largeTimelineOnlyRequestsNearbyThumbnails() {
        val sections = largeSections()
        val layout = JustifiedLayout.build(sections, 800f, 120f) { it.aspectRatio }

        // Width 800 -> available 796; 120-wide tiles with 2 gap: 6 per row.
        // 9 photos per section -> 2 rows per section (6 + 3).
        assertEquals(2, layout.rowsBySection[0].size)
        // Section height: 46 + 122 + 122 = 290.
        assertEquals(290f, layout.sectionStartsDp[1], 0.001f)

        val initial = VisibleItemsPlanner.visiblePhotos(
            layout, sections, scrollOffsetDp = 0f, viewportHeightDp = 600f,
        )
        assertTrue("initial request should not be empty", initial.isNotEmpty())
        assertTrue("initial request should be small, was ${initial.size}", initial.size < 100)
        assertFalse(initial.any { it.path == "/fixture/1999/0.mp4" })

        val afterScroll = VisibleItemsPlanner.visiblePhotos(
            layout, sections, scrollOffsetDp = 1200f, viewportHeightDp = 600f,
        )
        assertTrue("scrolling requests new photos", afterScroll.isNotEmpty())
        assertTrue("scrolled request should stay small, was ${afterScroll.size}", afterScroll.size < 150)
        val initialPaths = initial.map { it.path }.toSet()
        assertTrue(afterScroll.any { it.path !in initialPaths })
        assertFalse(afterScroll.any { it.path.startsWith("/fixture/0/") })
        assertFalse(afterScroll.any { it.path.startsWith("/fixture/1999/") })

        val allRequested = (initial.map { it.path } + afterScroll.map { it.path }).toSet()
        assertTrue(allRequested.size < 200)
        assertEquals(18_000, sections.sumOf { it.photos.size })
    }

    @Test
    fun entryRangeIsEmptyForEmptyLayout() {
        val layout = JustifiedLayout.build(emptyList(), 400f, 100f) { 1.0 }
        assertTrue(VisibleItemsPlanner.visibleEntryRange(layout, 0f, 800f).isEmpty())
        assertTrue(VisibleItemsPlanner.visiblePhotos(layout, emptyList(), 0f, 800f).isEmpty())
    }

    @Test
    fun photosForEntriesSkipsHeadersAndClampsRange() {
        val sections = listOf(
            DateSection("Day 0", listOf(photo("a.jpg"), photo("b.jpg"))),
            DateSection("Empty", emptyList()),
        )
        val layout = JustifiedLayout.build(sections, 400f, 100f) { 1.0 }
        // Entries: s0 header (0), s0 row (1), s1 header (2).
        assertEquals(3, layout.entries.size)

        assertTrue(VisibleItemsPlanner.photosForEntries(layout, sections, 0, 0).isEmpty())
        assertEquals(
            listOf("/fixture/a.jpg", "/fixture/b.jpg"),
            VisibleItemsPlanner.photosForEntries(layout, sections, 1, 2).map { it.path },
        )
        assertEquals(
            listOf("/fixture/a.jpg", "/fixture/b.jpg"),
            VisibleItemsPlanner.photosForEntries(layout, sections, -10, 1000).map { it.path },
        )
        assertTrue(VisibleItemsPlanner.photosForEntries(layout, sections, 2, 1).isEmpty())
    }

    @Test
    fun entryRangeMatchesInclusiveEdgeContacts() {
        val sections = listOf(
            DateSection("Day 0", listOf(photo("a.jpg"))),
            DateSection("Day 1", listOf(photo("b.jpg"))),
        )
        val layout = JustifiedLayout.build(sections, 400f, 100f) { 1.0 }
        // Entries: header 0..46, row 46..148, header 148..194, row 194..296.
        assertEquals(0..1, VisibleItemsPlanner.visibleEntryRange(layout, 0f, 46f, 0f))
        assertEquals(0..3, VisibleItemsPlanner.visibleEntryRange(layout, 100f, 100f, 100f))
        assertEquals(1..1, VisibleItemsPlanner.visibleEntryRange(layout, 46f, 0f, 0f))
        assertTrue(VisibleItemsPlanner.visibleEntryRange(layout, -100f, 0f, 0f).isEmpty())
        assertTrue(VisibleItemsPlanner.visibleEntryRange(layout, 100000f, 100f, 0f).isEmpty())
    }

    private fun photo(name: String) = PhotoItem(
        path = "/fixture/$name",
        name = name,
        album = "",
        sizeBytes = 1,
        modifiedAtMs = 1000,
        isVideo = false,
        aspectRatio = 1.0,
    )
}
