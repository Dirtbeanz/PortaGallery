package com.photoalbum.photo_gallery.data.metadata

import com.photoalbum.photo_gallery.TestFixtures
import java.io.File
import java.nio.file.Files
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

class GpsReaderTest {
    private lateinit var root: File

    @Before
    fun setUp() {
        root = Files.createTempDirectory("gps").toFile()
    }

    @After
    fun tearDown() {
        root.deleteRecursively()
    }

    @Test
    fun readsGpsFromJpegAndRejectsMissingTags() {
        val withGps = File(root, "gps.jpg").apply {
            writeBytes(TestFixtures.jpegWithMetadata(lat = 48.8566, lon = 2.3522))
        }
        val noGps = File(root, "plain.jpg").apply {
            writeBytes(TestFixtures.jpegWithMetadata(lat = null, lon = null))
        }
        val point = GpsReader.read(withGps)
        assertEquals(48.8566, point!!.lat, 0.001)
        assertEquals(2.3522, point.lon, 0.001)
        assertNull(GpsReader.read(noGps))
        assertNull(GpsReader.read(File(root, "missing.jpg")))
    }

    @Test
    fun candidateExtensionsMatchFlutterMap() {
        assertTrue(GpsReader.isCandidate("/a/b.JPG"))
        assertTrue(GpsReader.isCandidate("/a/b.jpeg"))
        assertTrue(GpsReader.isCandidate("/a/b.tif"))
        assertFalse(GpsReader.isCandidate("/a/b.png"))
        assertFalse(GpsReader.isCandidate("/a/b.mp4"))
    }
}
