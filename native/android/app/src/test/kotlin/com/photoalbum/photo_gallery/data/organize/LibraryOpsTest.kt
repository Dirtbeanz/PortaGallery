package com.photoalbum.photo_gallery.data.organize

import com.photoalbum.photo_gallery.data.db.TrashEntry
import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File
import java.nio.file.Files
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

class LibraryOpsTest {
    private lateinit var root: File

    @Before
    fun setUp() {
        root = Files.createTempDirectory("libops").toFile()
    }

    @After
    fun tearDown() {
        root.deleteRecursively()
    }

    private fun photo(file: File, album: String = file.parentFile.name): PhotoItem = PhotoItem(
        path = file.path,
        name = file.name,
        album = album,
        sizeBytes = file.length(),
        modifiedAtMs = file.lastModified(),
        isVideo = false,
        aspectRatio = 1.0,
    )

    @Test
    fun uniqueTargetPathAddsCounterWhenFileExists() {
        val ops = LibraryOps(root)
        val dir = File(root, "dir").apply { mkdirs() }
        val first = ops.uniqueTargetPath(dir, "a.jpg")
        assertEquals(File(dir, "a.jpg").path, first.path)
        first.writeText("x")
        val second = ops.uniqueTargetPath(dir, "a.jpg")
        assertEquals(File(dir, "a_1.jpg").path, second.path)
        second.writeText("y")
        val third = ops.uniqueTargetPath(dir, "a.jpg")
        assertEquals(File(dir, "a_2.jpg").path, third.path)
        assertEquals(first.path, ops.uniqueTargetPath(dir, "a.jpg", excludePath = first.path).path)
    }

    @Test
    fun renameAlbumRejectsBadNamesAndMovesFolder() {
        val ops = LibraryOps(root)
        val dir = File(root, "2024").apply { mkdirs() }
        File(dir, "a.jpg").writeText("a")
        File(root, "Other").mkdirs()

        assertFalse(ops.renameAlbum("", "New"))
        assertFalse(ops.renameAlbum("2024", " "))
        assertFalse(ops.renameAlbum("2024", "a/b"))
        assertFalse(ops.renameAlbum("2024", "Other"))
        assertFalse(ops.renameAlbum("Missing", "New"))
        assertFalse(ops.renameAlbum("2024", ".."))

        assertTrue(ops.renameAlbum("2024", "Trip"))
        assertFalse(dir.exists())
        assertTrue(File(root, "Trip/a.jpg").isFile)
    }

    @Test
    fun dissolveAlbumMovesFilesToRootWithUniqueNamesAndDeletesFolder() {
        val ops = LibraryOps(root)
        File(root, "a.jpg").writeText("root")
        val dir = File(root, "2024").apply { mkdirs() }
        File(dir, "a.jpg").writeText("dup")
        File(dir, "b.jpg").writeText("b")

        val moves = ops.dissolveAlbum("2024")
        assertEquals(2, moves.size)
        assertEquals(File(dir, "a.jpg").path to File(root, "a_1.jpg").path, moves.single { it.first.endsWith("a.jpg") })
        assertFalse(dir.exists())
        assertEquals("root", File(root, "a.jpg").readText())
        assertEquals("dup", File(root, "a_1.jpg").readText())
        assertEquals("b", File(root, "b.jpg").readText())
        assertTrue(ops.dissolveAlbum("").isEmpty())
        assertTrue(ops.dissolveAlbum("Missing").isEmpty())
    }

    @Test
    fun dissolveAlbumKeepsNestedAlbumFiles() {
        val ops = LibraryOps(root)
        val dir = File(root, "2024").apply { mkdirs() }
        File(dir, "a.jpg").writeText("a")
        val nested = File(dir, "Trip").apply { mkdirs() }
        File(nested, "b.jpg").writeText("b")

        assertEquals(1, ops.dissolveAlbum("2024").size)
        assertTrue(File(root, "a.jpg").isFile)
        assertEquals("b", File(nested, "b.jpg").readText())
    }

    @Test
    fun movePhotosCreatesTargetAlbumAndAvoidsSelfClash() {
        val ops = LibraryOps(root)
        val dir = File(root, "2024").apply { mkdirs() }
        val a = File(dir, "a.jpg").apply { writeText("a") }
        val b = File(dir, "b.jpg").apply { writeText("b") }
        File(root, "Trip").mkdirs()
        File(root, "Trip/a.jpg").writeText("existing")

        val moved = ops.movePhotosToAlbum(listOf(photo(a), photo(b)), "Trip")
        assertEquals(2, moved.size)
        assertEquals(a.path to File(root, "Trip/a_1.jpg").path, moved.single { it.first == a.path })
        assertFalse(a.exists())
        assertFalse(b.exists())
        assertEquals("existing", File(root, "Trip/a.jpg").readText())
        assertEquals("a", File(root, "Trip/a_1.jpg").readText())
        assertEquals("b", File(root, "Trip/b.jpg").readText())

        // Move back to root; name clash with self must not rename.
        assertEquals(1, ops.movePhotosToAlbum(listOf(photo(File(root, "Trip/b.jpg"))), "").size)
        assertEquals("b", File(root, "b.jpg").readText())

        val nested = File(root, "Trip/b.jpg").apply { writeText("c") }
        assertEquals(1, ops.movePhotosToAlbum(listOf(photo(nested)), "New/Nested").size)
        assertTrue(File(root, "New/Nested/b.jpg").isFile)
    }

    @Test
    fun restoreTrashItemReturnsFileToOriginalFolder() {
        val ops = LibraryOps(root)
        val trash = File(root, ".trash").apply { mkdirs() }
        val dir = File(root, "2024").apply { mkdirs() }
        val trashed = File(trash, "123_a.jpg").apply { writeText("trashed") }
        val item = TrashEntry(trashed.path, File(dir, "a.jpg").path, 123L)

        assertEquals(File(dir, "a.jpg").path, ops.restoreTrashItem(item)?.path)
        assertFalse(trashed.exists())
        assertEquals("trashed", File(dir, "a.jpg").readText())

        // Clash with an existing file gets a unique name.
        val trashed2 = File(trash, "124_a.jpg").apply { writeText("second") }
        val item2 = TrashEntry(trashed2.path, File(dir, "a.jpg").path, 124L)
        assertEquals(File(dir, "a_1.jpg").path, ops.restoreTrashItem(item2)?.path)
        assertEquals("second", File(dir, "a_1.jpg").readText())

        // Missing source and missing original folder.
        assertNull(ops.restoreTrashItem(TrashEntry(File(trash, "gone.jpg").path, File(dir, "gone.jpg").path, 1L)))
        val trashed3 = File(trash, "125_x.jpg").apply { writeText("x") }
        val goneDir = File(root, "GoneFolder")
        assertEquals(File(goneDir, "x.jpg").path, ops.restoreTrashItem(TrashEntry(trashed3.path, File(goneDir, "x.jpg").path, 125L))?.path)
        assertEquals("x", File(goneDir, "x.jpg").readText())
    }
}
