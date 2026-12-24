package com.photoalbum.photo_gallery.ui.grid

import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.time.LocalDateTime
import java.time.ZoneId
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class DateGrouperTest {
    private fun millis(y: Int, m: Int, d: Int, h: Int = 12, min: Int = 0): Long =
        LocalDateTime.of(y, m, d, h, min).atZone(ZoneId.systemDefault()).toInstant().toEpochMilli()

    private fun photo(
        name: String,
        modified: Long,
        taken: Long? = null,
    ) = PhotoItem(
        path = "/lib/$name",
        name = name,
        album = "",
        sizeBytes = 1,
        modifiedAtMs = modified,
        isVideo = false,
        dateTakenMs = taken,
    )

    @Test
    fun dateKeysChangeWithZoomLevel() {
        val ms = millis(2024, 3, 4)
        assertEquals(0, DateGrouper.groupLevel(0))
        assertEquals(0, DateGrouper.groupLevel(1))
        assertEquals(1, DateGrouper.groupLevel(2))
        assertEquals(2, DateGrouper.groupLevel(3))
        assertEquals(2, DateGrouper.groupLevel(4))
        assertEquals("2024", DateGrouper.dateKey(ms, 0))
        assertEquals("2024", DateGrouper.dateKey(ms, -1))
        assertEquals("2024", DateGrouper.dateKey(ms, 1))
        assertEquals("2024-03", DateGrouper.dateKey(ms, 2))
        assertEquals("2024-03-04", DateGrouper.dateKey(ms, 3))
        assertEquals("2024-03-04", DateGrouper.dateKey(ms, 4))
    }

    @Test
    fun groupsByYearMonthAndDayWithMatchingLabels() {
        val photos = listOf(
            photo("a.jpg", modified = 10, taken = millis(2024, 3, 4)),
            photo("b.jpg", modified = 10, taken = millis(2024, 3, 5)),
            photo("c.jpg", modified = 10, taken = millis(2023, 12, 31)),
        )
        val mode = SortMode(SortField.DATE_TAKEN, SortOrder.DESCENDING)

        for (zoom in listOf(0, 1)) {
            val byYear = DateGrouper.buildSections(photos, mode, zoom)
            assertEquals(listOf("2024", "2023"), byYear.map { it.header })
            assertEquals(listOf("a.jpg", "b.jpg"), byYear[0].photos.map { it.name })
            assertEquals(listOf("c.jpg"), byYear[1].photos.map { it.name })
        }

        val byMonth = DateGrouper.buildSections(photos, mode, 2)
        assertEquals(listOf("March 2024", "December 2023"), byMonth.map { it.header })
        assertEquals(listOf("a.jpg", "b.jpg"), byMonth[0].photos.map { it.name })

        val byDay = DateGrouper.buildSections(photos, mode, 3)
        assertEquals(
            listOf("Tuesday, March 5, 2024", "Monday, March 4, 2024", "Sunday, December 31, 2023"),
            byDay.map { it.header },
        )
        assertEquals(listOf("a.jpg"), byDay[1].photos.map { it.name })
        assertEquals(byDay, DateGrouper.buildSections(photos, mode, 4))
    }

    @Test
    fun dateTakenGroupingFallsBackToModifiedTime() {
        val photos = listOf(
            photo("taken.jpg", modified = 1, taken = millis(2024, 3, 4)),
            photo("undated.jpg", modified = millis(2022, 1, 15)),
        )
        val sections = DateGrouper.buildSections(
            photos,
            SortMode(SortField.DATE_TAKEN, SortOrder.DESCENDING),
            0,
        )
        assertEquals(listOf("2024", "2022"), sections.map { it.header })
    }

    @Test
    fun nonDateSortGroupsByModifiedTimeAndKeepsSortOrder() {
        val photos = listOf(
            photo("b.jpg", modified = millis(2024, 3, 4), taken = millis(2019, 1, 1)),
            photo("a.jpg", modified = millis(2022, 1, 15), taken = millis(2018, 1, 1)),
        )
        val sorted = PhotoSorter.sort(photos, SortMode(SortField.NAME, SortOrder.ASCENDING))
        assertEquals(listOf("a.jpg", "b.jpg"), sorted.map { it.name })

        // Even though photos are sorted by name, groups use modified dates.
        val sections = DateGrouper.buildSections(sorted, SortMode(SortField.NAME, SortOrder.ASCENDING), 0)
        assertEquals(listOf("2022", "2024"), sections.map { it.header })
        assertEquals(listOf("a.jpg"), sections[0].photos.map { it.name })
        assertEquals(listOf("b.jpg"), sections[1].photos.map { it.name })

        val descending = DateGrouper.buildSections(
            sorted,
            SortMode(SortField.DATE_MODIFIED, SortOrder.DESCENDING),
            0,
        )
        assertEquals(listOf("2024", "2022"), descending.map { it.header })
    }

    @Test
    fun emptyListMakesNoSections() {
        assertTrue(DateGrouper.buildSections(emptyList(), SortMode(), 2).isEmpty())
    }

    @Test
    fun labelsMatchFlutterFallbacksAndWeekdays() {
        assertEquals("March 2024", DateLabels.monthYearLabel(2024, 3))
        assertEquals("2024-13", DateLabels.monthYearLabel(2024, 13))
        assertEquals("2024-0", DateLabels.monthYearLabel(2024, 0))
        assertEquals("Monday, March 4, 2024", DateLabels.daySectionLabel(2024, 3, 4))
        assertEquals("Sunday, March 3, 2024", DateLabels.daySectionLabel(2024, 3, 3))
        assertEquals("2024-02-30", DateLabels.daySectionLabel(2024, 2, 30))
        assertEquals("2024-13-1", DateLabels.daySectionLabel(2024, 13, 1))

        assertEquals("2024", DateLabels.sectionLabel("2024"))
        assertEquals("March 2024", DateLabels.sectionLabel("2024-03"))
        assertEquals("Monday, March 4, 2024", DateLabels.sectionLabel("2024-03-04"))
        assertEquals("abc-def", DateLabels.sectionLabel("abc-def"))
        assertEquals("2024-xx", DateLabels.sectionLabel("2024-xx"))
        assertEquals("2024-03-xx", DateLabels.sectionLabel("2024-03-xx"))
    }
}
