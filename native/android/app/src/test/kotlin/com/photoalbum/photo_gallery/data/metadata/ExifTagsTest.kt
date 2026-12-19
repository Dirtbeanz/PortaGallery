package com.photoalbum.photo_gallery.data.metadata

import com.photoalbum.photo_gallery.TestFixtures
import java.io.File
import java.nio.file.Files
import java.time.LocalDateTime
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Before
import org.junit.Test

class ExifTagsTest {
    private lateinit var dir: File

    @Before
    fun setUp() {
        dir = Files.createTempDirectory("exif-tags").toFile()
    }

    @After
    fun tearDown() {
        dir.deleteRecursively()
    }

    @Test
    fun parsesCameraGpsAndDimensions() {
        val meta = ExifTags.parseJpeg(TestFixtures.jpegWithMetadata())
        assertEquals(600, meta.width)
        assertEquals(400, meta.height)
        assertEquals("600 × 400", meta.dimensionsLabel)
        assertEquals(LocalDateTime.of(2024, 3, 4, 10, 0), meta.dateTaken)
        assertEquals("TestCam", meta.cameraMake)
        assertEquals("Model X", meta.cameraModel)
        assertEquals("400", meta.iso)
        assertEquals("f/2.8", meta.aperture)
        assertEquals("1/250 s", meta.shutterSpeed)
        assertEquals("50 mm", meta.focalLength)
        assertEquals(48.8566, meta.gpsLatitude!!, 0.0001)
        assertEquals(2.3522, meta.gpsLongitude!!, 0.0001)
    }

    @Test
    fun southWestRefsAreNegative() {
        val meta = ExifTags.parseJpeg(
            TestFixtures.jpegWithMetadata(lat = 33.8688, lon = 151.2093, latRef = "S", lonRef = "W"),
        )
        assertEquals(-33.8688, meta.gpsLatitude!!, 0.0001)
        assertEquals(-151.2093, meta.gpsLongitude!!, 0.0001)
    }

    @Test
    fun wholeSecondAndApertureValuesFormatAsText() {
        val meta = ExifTags.parseJpeg(
            TestFixtures.jpegWithMetadata(
                fNumberNum = 2,
                fNumberDen = 1,
                exposureNum = 2,
                exposureDen = 1,
                focalNum = 42,
                focalDen = 10,
            ),
        )
        assertEquals("f/2", meta.aperture)
        assertEquals("2 s", meta.shutterSpeed)
        assertEquals("4.2 mm", meta.focalLength)
    }

    @Test
    fun jpegWithoutExifUsesSofDimensions() {
        val meta = ExifTags.parseJpeg(TestFixtures.jpegWithDimensions(640, 480))
        assertEquals(640, meta.width)
        assertEquals(480, meta.height)
        assertNull(meta.cameraMake)
        assertNull(meta.aperture)
        assertNull(meta.gpsLatitude)
        assertNull(meta.dateTaken)
    }

    @Test
    fun readsFromFileAndHandlesMissingAndNonJpeg() {
        val file = File(dir, "photo.jpg")
        file.writeBytes(TestFixtures.jpegWithMetadata())
        val fromFile = ExifTags.read(file)
        assertEquals("TestCam", fromFile.cameraMake)
        assertEquals("400", fromFile.iso)

        assertEquals("Unknown", ExifTags.read(File(dir, "missing.jpg")).dimensionsLabel)
        val text = File(dir, "note.txt").apply { writeText("hello world, not a jpeg") }
        assertEquals("Unknown", ExifTags.read(text).dimensionsLabel)
    }
}
