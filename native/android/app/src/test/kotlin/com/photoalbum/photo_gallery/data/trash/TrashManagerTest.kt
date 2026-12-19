package com.photoalbum.photo_gallery.data.trash

import com.photoalbum.photo_gallery.data.db.TrashEntry
import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File
import java.nio.file.Files
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

class TrashManagerTest {
    private lateinit var root: File

    @Before
    fun setUp() {
        root = Files.createTempDirectory("trash-lib").toFile()
    }

    @After
    fun tearDown() {
        root.deleteRecursively()
    }

    private fun photo(file: File) = PhotoItem(
        path = file.path,
        name = file.name,
        album = "",
        sizeBytes = file.length(),
        modifiedAtMs = 1L,
        isVideo = false,
        aspectRatio = 1.0,
    )

    @Test
    fun uniqueTrashNameUsesStampThenCounter() {
        assertEquals("123_a.jpg", TrashPlanner.uniqueTrashName("a.jpg", 123L) { false })
        val taken = setOf("123_a.jpg", "123_1_a.jpg")
        assertEquals("123_2_a.jpg", TrashPlanner.uniqueTrashName("a.jpg", 123L) { it in taken })
    }

    @Test
    fun movesFileToTrashAndReportsEntry() {
        val dir = File(root, "2024").apply { mkdirs() }
        val source = File(dir, "a.jpg").apply { writeText("jpeg") }
        val reported = mutableListOf<List<TrashEntry>>()
        val manager = TrashManager(root) { reported.add(it) }

        val entries = manager.moveToTrash(listOf(photo(source)), nowMs = 1234L)

        val target = File(File(root, ".trash"), "1234_a.jpg")
        assertEquals(1, entries.size)
        assertEquals(target.path, entries[0].trashedPath)
        assertEquals(source.path, entries[0].originalPath)
        assertEquals(1234L, entries[0].deletedAtMs)
        assertTrue(target.isFile)
        assertFalse(source.exists())
        assertEquals("jpeg", target.readText())
        assertEquals(entries, reported.single())
    }

    @Test
    fun collisionAddsCounter() {
        val trash = File(root, ".trash").apply { mkdirs() }
        File(trash, "1234_a.jpg").writeText("one")
        File(trash, "1234_1_a.jpg").writeText("two")
        val source = File(root, "a.jpg").apply { writeText("three") }

        val entries = TrashManager(root).moveToTrash(listOf(photo(source)), nowMs = 1234L)

        val target = File(trash, "1234_2_a.jpg")
        assertEquals(target.path, entries.single().trashedPath)
        assertEquals("three", target.readText())
        assertFalse(source.exists())
    }

    @Test
    fun missingSourceStillRecordsEntry() {
        val source = File(root, "gone.jpg")
        val entries = TrashManager(root).moveToTrash(listOf(photo(source)), nowMs = 99L)

        val target = File(File(root, ".trash"), "99_gone.jpg")
        assertEquals(target.path, entries.single().trashedPath)
        assertFalse(target.exists())
    }

    @Test
    fun emptyListDoesNothing() {
        val reported = mutableListOf<List<TrashEntry>>()
        val entries = TrashManager(root) { reported.add(it) }.moveToTrash(emptyList(), nowMs = 5L)
        assertTrue(entries.isEmpty())
        assertTrue(reported.isEmpty())
        assertFalse(File(root, ".trash").exists())
    }
}
