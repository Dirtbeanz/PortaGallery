package com.photoalbum.photo_gallery.data.transfer

import com.photoalbum.photo_gallery.TestFixtures
import java.io.File
import java.nio.file.Files
import java.time.LocalDateTime
import java.time.ZoneId
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

class PhotoTransferTest {
    private lateinit var root: File
    private lateinit var library: File
    private lateinit var source: File

    @Before
    fun setUp() {
        root = Files.createTempDirectory("transfer").toFile()
        library = File(root, "lib").apply { mkdirs() }
        source = File(root, "src.jpg").apply {
            writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:03:04 10:00:00", 300, 200))
        }
    }

    @After
    fun tearDown() {
        root.deleteRecursively()
    }

    @Test
    fun importCopiesFileAndStampsCaptureDate() {
        val transfer = PhotoTransfer(library)
        val imported = transfer.importFile(source)
        assertNotNull(imported)
        assertTrue(imported!!.isFile)
        assertTrue(source.isFile)
        assertEquals(source.readBytes().toList(), imported.readBytes().toList())

        val expected = LocalDateTime.of(2024, 3, 4, 10, 0)
            .atZone(ZoneId.systemDefault()).toInstant().toEpochMilli()
        val diff = kotlin.math.abs(imported.lastModified() - expected)
        assertTrue("stamp $diff ms off", diff < 2000)
    }

    @Test
    fun importUsesSubFolderAndUniqueName() {
        val transfer = PhotoTransfer(library)
        val first = transfer.importFile(source, "Trip")!!
        assertEquals(File(library, "Trip/src.jpg").path, first.path)
        val second = transfer.importFile(source, "Trip")!!
        assertEquals(File(library, "Trip/src_1.jpg").path, second.path)
        // Bad folder names are rejected.
        assertNull(transfer.importFile(source, "../escape"))
        assertNull(transfer.importFile(source, "a\\b"))
    }

    @Test
    fun importFallsBackToSourceModifiedTimeAndSkipsUnsupported() {
        val plain = File(root, "plain.png").apply { writeBytes(byteArrayOf(1, 2, 3)) }
        plain.setLastModified(1_600_000_000_000L)
        val transfer = PhotoTransfer(library)
        val imported = transfer.importFile(plain)!!
        assertEquals(1_600_000_000_000L, imported.lastModified())
        assertNull(transfer.importFile(File(root, "missing.jpg")))
    }

    @Test
    fun exportNeverOverwritesExistingFile() {
        val downloads = File(root, "downloads")
        val transfer = PhotoTransfer(library)
        val first = transfer.exportFile(source, downloads)!!
        assertEquals(File(downloads, "src.jpg").path, first.path)
        File(downloads, "src.jpg").writeText("existing")
        val second = transfer.exportFile(source, downloads)!!
        assertEquals(File(downloads, "src_1.jpg").path, second.path)
        assertEquals("existing", File(downloads, "src.jpg").readText())
        assertFalse(second.readText() == "existing")
        assertNull(transfer.exportFile(File(root, "missing.jpg"), downloads))
    }
}
