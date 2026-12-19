package com.photoalbum.photo_gallery.ui.library

import com.photoalbum.photo_gallery.data.db.PhotoNote
import com.photoalbum.photo_gallery.data.model.PhotoItem
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class LibraryFiltersTest {
    private fun photo(name: String, album: String = "") = PhotoItem(
        path = "/lib/$name",
        name = name,
        album = album,
        sizeBytes = 10,
        modifiedAtMs = 1L,
        isVideo = false,
    )

    @Test
    fun searchMatchesNameTagsAndCommentsIgnoringCase() {
        val a = photo("Beach.jpg")
        val b = photo("b.jpg")
        val notes = mapOf(
            b.path to PhotoNote(tags = listOf("Family", "2024"), comment = "Sunset at the pier"),
        )
        assertEquals(listOf(a), LibrarySearch.filter(listOf(a, b), notes, "beach"))
        assertEquals(listOf(b), LibrarySearch.filter(listOf(a, b), notes, "FAMILY"))
        assertEquals(listOf(b), LibrarySearch.filter(listOf(a, b), notes, "sunset"))
        assertEquals(listOf(b), LibrarySearch.filter(listOf(a, b), notes, "  pier "))
        assertTrue(LibrarySearch.filter(listOf(a, b), notes, "zzz").isEmpty())
        assertEquals(listOf(a, b), LibrarySearch.filter(listOf(a, b), notes, "   "))
        assertTrue(LibrarySearch.matches(a, null, ""))
        assertFalse(LibrarySearch.matches(a, null, "b.jpg"))
    }

    @Test
    fun albumBuilderGroupsFoldersAndAddsEmptyTopLevelFolders() {
        val photos = listOf(
            photo("a.jpg", "2024"),
            photo("b.jpg", "2024"),
            photo("c.jpg", "Trip/Beach"),
            photo("root.jpg", ""),
        )
        val albums = AlbumBuilder.build(photos, listOf("2024", "Empty Folder", "Trip"))
        assertEquals(listOf("2024", "Empty Folder", "Photos", "Trip", "Trip/Beach"), albums.map { it.name })
        val byName = albums.associateBy { it.name }
        assertEquals(2, byName.getValue("2024").photoCount)
        assertEquals("/lib/a.jpg", byName.getValue("2024").coverPhotoPath)
        assertEquals(0, byName.getValue("Empty Folder").photoCount)
        assertEquals("", byName.getValue("Empty Folder").coverPhotoPath)
        assertEquals(1, byName.getValue("Photos").photoCount)
        assertEquals("/lib/c.jpg", byName.getValue("Trip/Beach").coverPhotoPath)
        assertEquals(0, byName.getValue("Trip").photoCount)
        assertEquals("Beach", AlbumBuilder.title("Trip/Beach"))
        assertEquals("Photos", AlbumBuilder.title(""))
    }

    @Test
    fun albumBuilderWithoutFoldersUsesPhotosOnly() {
        assertTrue(AlbumBuilder.build(emptyList()).isEmpty())
        val albums = AlbumBuilder.build(listOf(photo("a.jpg", "2024")))
        assertEquals(listOf("2024"), albums.map { it.name })
    }
}
