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

class ExifDatesTest {
    private lateinit var root: File

    @Before
    fun setUp() {
        root = Files.createTempDirectory("exif-date-test").toFile()
    }

    @After
    fun tearDown() {
        root.deleteRecursively()
    }

    private fun write(name: String, bytes: ByteArray): File =
        File(root, name).apply { writeBytes(bytes) }

    @Test
    fun prefersDateTimeOriginalOverFileDateTime() {
        val file = write(
            "dates.jpg",
            TestFixtures.jpegWithExifTiff(
                TestFixtures.tiff(
                    modification = "2026:09:24 13:49:00",
                    original = "2022:05:10 15:46:43",
                ),
            ),
        )

        assertEquals(LocalDateTime.of(2022, 5, 10, 15, 46, 43), ExifDates.read(file))
    }

    @Test
    fun fallsBackToFileDateTimeWhenOriginalIsMissing() {
        val file = write(
            "fallback.jpg",
            TestFixtures.jpegWithExifTiff(TestFixtures.tiff(modification = "2021:01:02 03:04:05")),
        )

        assertEquals(LocalDateTime.of(2021, 1, 2, 3, 4, 5), ExifDates.read(file))
    }

    @Test
    fun fallsBackToDigitizedThenModification() {
        val digitizedOnly = write(
            "digitized.jpg",
            TestFixtures.jpegWithExifTiff(
                TestFixtures.tiff(
                    modification = "2026:01:01 00:00:00",
                    digitized = "2020:06:07 08:09:10",
                ),
            ),
        )
        assertEquals(LocalDateTime.of(2020, 6, 7, 8, 9, 10), ExifDates.read(digitizedOnly))

        val withOriginal = write(
            "original.jpg",
            TestFixtures.jpegWithExifTiff(
                TestFixtures.tiff(
                    modification = "2026:01:01 00:00:00",
                    original = "2018:03:04 05:06:07",
                    digitized = "2020:06:07 08:09:10",
                ),
            ),
        )
        assertEquals(LocalDateTime.of(2018, 3, 4, 5, 6, 7), ExifDates.read(withOriginal))
    }

    @Test
    fun readsBigEndianExif() {
        val file = write(
            "big-endian.jpg",
            TestFixtures.jpegWithExifTiff(
                TestFixtures.tiff(little = false, original = "2017:11:12 13:14:15"),
            ),
        )

        assertEquals(LocalDateTime.of(2017, 11, 12, 13, 14, 15), ExifDates.read(file))
    }

    @Test
    fun ignoresInvalidDatesAndOutOfRangeYears() {
        val badDate = write(
            "bad.jpg",
            TestFixtures.jpegWithExifTiff(TestFixtures.tiff(original = "2022:02:30 10:00:00")),
        )
        assertNull(ExifDates.read(badDate))

        val oldYear = write(
            "old.jpg",
            TestFixtures.jpegWithExifTiff(TestFixtures.tiff(original = "1850:01:01 00:00:00")),
        )
        assertNull(ExifDates.read(oldYear))

        val future = write(
            "future.jpg",
            TestFixtures.jpegWithExifTiff(TestFixtures.tiff(original = "2150:01:01 00:00:00")),
        )
        assertNull(ExifDates.read(future))
    }

    @Test
    fun readsExifDateFromHeicContainer() {
        val file = write("photo.heic", TestFixtures.heicWithExifDate("2019:07:04 12:34:56"))

        assertEquals(LocalDateTime.of(2019, 7, 4, 12, 34, 56), ExifDates.readHeic(file))
        assertEquals(LocalDateTime.of(2019, 7, 4, 12, 34, 56), ExifDates.read(file))
    }

    @Test
    fun returnsNullForNonHeicAndNonJpeg() {
        val jpg = write("photo.jpg", byteArrayOf(0xFF.toByte(), 0xD8.toByte(), 0xFF.toByte(), 0xD9.toByte()))
        assertNull(ExifDates.readHeic(jpg))
        assertNull(ExifDates.read(jpg))

        val random = write("random.bin", ByteArray(200) { 1 })
        assertNull(ExifDates.read(random))
    }

    @Test
    fun readHandlesBothJpegAndHeic() {
        val jpeg = write(
            "a.jpg",
            TestFixtures.jpegWithExifTiff(TestFixtures.tiff(original = "2020:02:03 04:05:06")),
        )
        val heic = write("b.heic", TestFixtures.heicWithExifDate("2021:03:04 05:06:07"))

        assertEquals(LocalDateTime.of(2020, 2, 3, 4, 5, 6), ExifDates.read(jpeg))
        assertEquals(LocalDateTime.of(2021, 3, 4, 5, 6, 7), ExifDates.read(heic))
    }

    @Test
    fun missingFileReturnsNull() {
        assertNull(ExifDates.read(File(root, "missing.jpg")))
        assertNull(ExifDates.readHeic(File(root, "missing.heic")))
    }
}
