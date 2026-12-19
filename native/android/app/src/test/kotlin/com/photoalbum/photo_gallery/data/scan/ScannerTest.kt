package com.photoalbum.photo_gallery.data.scan

import java.io.File
import java.nio.file.Files
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.Before
import org.junit.Test

class ScannerTest {
    private lateinit var root: File

    @Before
    fun setUp() {
        root = Files.createTempDirectory("scan-test").toFile()
    }

    @After
    fun tearDown() {
        root.deleteRecursively()
    }

    private fun touch(relative: String, modifiedMs: Long = 1_700_000_000_000L): File {
        val file = File(root, relative)
        file.parentFile.mkdirs()
        file.writeBytes(byteArrayOf(1, 2, 3))
        file.setLastModified(modifiedMs)
        return file
    }

    @Test
    fun scansSupportedFilesAndBuildsAlbums() {
        touch("a.jpg")
        touch("b.png")
        touch("ignore.txt")
        touch("Vacation/beach.jpg")
        touch(".hidden/secret.jpg")

        val photos = Scanner().scan(root)

        assertEquals(3, photos.size)
        assertTrue(photos.any { it.album == "Vacation" && it.name == "beach.jpg" })
        assertTrue(photos.any { it.album == "" && it.name == "a.jpg" })
        assertFalse(photos.any { it.path.contains("ignore.txt") })
        assertFalse(photos.any { it.path.contains(".hidden") })
    }

    @Test
    fun usesNestedRelativeAlbumPathAndVideoFlag() {
        touch("Trip/Day1/clip.MP4")
        touch("Trip/Day1/photo.HEIC")

        val photos = Scanner().scan(root)

        val video = photos.single { it.name == "clip.MP4" }
        assertEquals("Trip/Day1", video.album)
        assertTrue(video.isVideo)
        val image = photos.single { it.name == "photo.HEIC" }
        assertFalse(image.isVideo)
        assertEquals("Trip/Day1", image.album)
    }

    @Test
    fun includesHiddenFoldersWhenEnabled() {
        touch(".hidden/secret.jpg")
        touch(".secret-dir/photo.jpg")
        File(root, ".nomedia").writeText("")
        touch("visible.jpg")

        val photos = Scanner(showHidden = true).scan(root)

        assertEquals(3, photos.size)
        assertTrue(photos.any { it.path.contains("secret.jpg") })
        assertTrue(photos.any { it.path.contains("photo.jpg") })
        assertTrue(photos.any { it.name == "visible.jpg" })
        // With hidden folders off, the root .nomedia file hides the whole root.
        assertTrue(Scanner(showHidden = false).scan(root).isEmpty())
    }

    @Test
    fun nomediaSkipsFolderAndSubfolders() {
        touch("Private/photo.jpg")
        File(root, "Private/.nomedia").writeText("")
        touch("Private/Sub/deep.jpg")
        touch("Public/ok.jpg")

        val photos = Scanner().scan(root)

        assertEquals(1, photos.size)
        assertEquals("Public", photos.single().album)
    }

    @Test
    fun trashFolderAtRootIsAlwaysSkipped() {
        touch(".trash/old.jpg")
        touch("keep.jpg")

        assertEquals(1, Scanner(showHidden = false).scan(root).size)
        val withHidden = Scanner(showHidden = true).scan(root)
        assertEquals(1, withHidden.size)
        assertEquals("keep.jpg", withHidden.single().name)
    }

    @Test
    fun nestedTrashFolderIsScannedWhenHiddenEnabled() {
        touch("Album/.trash/old.jpg")

        assertEquals(0, Scanner(showHidden = false).scan(root).size)
        assertEquals(1, Scanner(showHidden = true).scan(root).size)
    }

    @Test
    fun doesNotFollowDirectorySymlinks() {
        val outside = Files.createTempDirectory("scan-outside").toFile()
        try {
            File(outside, "link.jpg").writeBytes(byteArrayOf(1))
            val link = File(root, "linked")
            try {
                Files.createSymbolicLink(link.toPath(), outside.toPath())
            } catch (_: Exception) {
                assumeTrue("Symlinks are not supported here", false)
            }
            val fileLink = File(root, "file-link.jpg")
            Files.createSymbolicLink(fileLink.toPath(), File(outside, "link.jpg").toPath())

            val photos = Scanner().scan(root)

            assertEquals(0, photos.size)
        } finally {
            outside.deleteRecursively()
        }
    }

    @Test
    fun sortsByModifiedTimeNewestFirst() {
        touch("old.jpg", modifiedMs = 1_000_000_000_000L)
        touch("new.jpg", modifiedMs = 1_700_000_000_000L)
        touch("mid.jpg", modifiedMs = 1_500_000_000_000L)

        val names = Scanner().scan(root).map { it.name }

        assertEquals(listOf("new.jpg", "mid.jpg", "old.jpg"), names)
    }

    @Test
    fun unreadableFolderIsSkipped() {
        assumeTrue("Root can read any folder", System.getProperty("user.name") != "root")
        val locked = File(root, "locked").apply { mkdirs() }
        File(locked, "inside.jpg").writeBytes(byteArrayOf(1))
        touch("ok.jpg")
        locked.setReadable(false, false)
        try {
            val photos = Scanner().scan(root)
            assertEquals(listOf("ok.jpg"), photos.map { it.name })
        } finally {
            locked.setReadable(true, false)
        }
    }

    @Test
    fun missingRootReturnsEmptyList() {
        assertTrue(Scanner().scan(File(root, "missing")).isEmpty())
    }

    @Test
    fun extensionRulesMatchSpec() {
        listOf("x.jpg", "x.JPEG", "x.heic", "x.dng", "x.mp4", "x.MKV", "x.webm").forEach {
            assertTrue(it, MediaTypes.isSupported(it))
        }
        listOf("x.pdf", "x.txt", "noext", ".jpg").forEach {
            assertFalse(it, MediaTypes.isSupported(it))
        }
        assertTrue(MediaTypes.isVideoPath("x.mp4"))
        assertFalse(MediaTypes.isVideoPath("x.jpg"))
        assertTrue(MediaTypes.isRawPath("x.CR3"))
        assertFalse(MediaTypes.isRawPath("x.jpg"))
    }
}
