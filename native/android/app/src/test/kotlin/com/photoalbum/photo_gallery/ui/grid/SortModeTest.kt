package com.photoalbum.photo_gallery.ui.grid

import com.photoalbum.photo_gallery.data.model.PhotoItem
import org.junit.Assert.assertEquals
import org.junit.Test

class SortModeTest {
    private fun photo(
        name: String,
        size: Long = 10,
        modified: Long = 1000,
        taken: Long? = null,
    ) = PhotoItem(
        path = "/lib/$name",
        name = name,
        album = "",
        sizeBytes = size,
        modifiedAtMs = modified,
        isVideo = false,
        dateTakenMs = taken,
    )

    @Test
    fun defaultModeAndLabelsMatchFlutter() {
        assertEquals(SortMode(SortField.DATE_TAKEN, SortOrder.DESCENDING), SortMode())
        assertEquals("Date taken ↓", SortMode().label)
        assertEquals("Name ↑", SortMode(SortField.NAME, SortOrder.ASCENDING).label)
        assertEquals("Date modified ↓", SortMode(SortField.DATE_MODIFIED, SortOrder.DESCENDING).label)
        assertEquals("Size ↑", SortMode(SortField.SIZE, SortOrder.ASCENDING).label)
    }

    @Test
    fun sortsByNameCaseInsensitive() {
        val input = listOf(photo("banana.jpg"), photo("Apple.jpg"), photo("cherry.jpg"))
        assertEquals(
            listOf("Apple.jpg", "banana.jpg", "cherry.jpg"),
            PhotoSorter.sort(input, SortMode(SortField.NAME, SortOrder.ASCENDING)).map { it.name },
        )
        assertEquals(
            listOf("cherry.jpg", "banana.jpg", "Apple.jpg"),
            PhotoSorter.sort(input, SortMode(SortField.NAME, SortOrder.DESCENDING)).map { it.name },
        )
    }

    @Test
    fun sortsByModifiedTime() {
        val input = listOf(
            photo("a.jpg", modified = 300),
            photo("b.jpg", modified = 100),
            photo("c.jpg", modified = 200),
        )
        assertEquals(
            listOf("b.jpg", "c.jpg", "a.jpg"),
            PhotoSorter.sort(input, SortMode(SortField.DATE_MODIFIED, SortOrder.ASCENDING)).map { it.name },
        )
        assertEquals(
            listOf("a.jpg", "c.jpg", "b.jpg"),
            PhotoSorter.sort(input, SortMode(SortField.DATE_MODIFIED, SortOrder.DESCENDING)).map { it.name },
        )
    }

    @Test
    fun dateTakenSortFallsBackToModifiedTime() {
        val input = listOf(
            photo("no-date.jpg", modified = 200, taken = null),
            photo("new.jpg", modified = 50, taken = 300),
            photo("old.jpg", modified = 400, taken = 100),
        )
        assertEquals(
            listOf("old.jpg", "no-date.jpg", "new.jpg"),
            PhotoSorter.sort(input, SortMode(SortField.DATE_TAKEN, SortOrder.ASCENDING)).map { it.name },
        )
        assertEquals(
            listOf("new.jpg", "no-date.jpg", "old.jpg"),
            PhotoSorter.sort(input, SortMode(SortField.DATE_TAKEN, SortOrder.DESCENDING)).map { it.name },
        )
    }

    @Test
    fun sortsBySizeAndKeepsInputOrderForTies() {
        val input = listOf(
            photo("a.jpg", size = 500),
            photo("b.jpg", size = 100),
            photo("c.jpg", size = 500),
        )
        assertEquals(
            listOf("b.jpg", "a.jpg", "c.jpg"),
            PhotoSorter.sort(input, SortMode(SortField.SIZE, SortOrder.ASCENDING)).map { it.name },
        )
        assertEquals(
            listOf("a.jpg", "c.jpg", "b.jpg"),
            PhotoSorter.sort(input, SortMode(SortField.SIZE, SortOrder.DESCENDING)).map { it.name },
        )
    }
}
