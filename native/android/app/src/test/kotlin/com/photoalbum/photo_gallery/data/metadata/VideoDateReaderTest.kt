package com.photoalbum.photo_gallery.data.metadata

import com.photoalbum.photo_gallery.TestFixtures
import java.io.File
import java.nio.file.Files
import java.time.Instant
import java.time.LocalDateTime
import java.time.ZoneId
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Before
import org.junit.Test

class VideoDateReaderTest {
    private lateinit var root: File

    @Before
    fun setUp() {
        root = Files.createTempDirectory("video-date-test").toFile()
    }

    @After
    fun tearDown() {
        root.deleteRecursively()
    }

    private fun write(name: String, bytes: ByteArray): File =
        File(root, name).apply { writeBytes(bytes) }

    private fun expected(unixSeconds: Long): LocalDateTime =
        LocalDateTime.ofInstant(Instant.ofEpochSecond(unixSeconds), ZoneId.systemDefault())

    private val unix = 1_700_000_000L
    private val mp4Seconds = unix + 2_082_844_800L

    @Test
    fun readsVersion0CreationTime() {
        val file = write("clip.mp4", TestFixtures.mp4WithMvhd(mp4Seconds))

        assertEquals(expected(unix), VideoDateReader.read(file))
    }

    @Test
    fun readsVersion1CreationTime() {
        val file = write("clip.mov", TestFixtures.mp4WithMvhd(mp4Seconds, version = 1))

        assertEquals(expected(unix), VideoDateReader.read(file))
    }

    @Test
    fun findsMvhdAtEndOfLargeFile() {
        val file = write("large.mp4", TestFixtures.mp4WithMvhd(mp4Seconds, headPad = 300_000))

        assertEquals(expected(unix), VideoDateReader.read(file))
    }

    @Test
    fun ignoresZeroAndOutOfRangeDates() {
        assertNull(VideoDateReader.read(write("zero.mp4", TestFixtures.mp4WithMvhd(0))))

        // 1980-01-01 UTC is before the 1990 lower limit.
        val before1990 = 315_532_800L + 2_082_844_800L
        assertNull(VideoDateReader.read(write("old.mp4", TestFixtures.mp4WithMvhd(before1990))))

        // Version 1 with a non-zero high word is skipped, as in Flutter.
        val version1LowOnly = write("future.mp4", TestFixtures.mp4WithMvhd(mp4Seconds, version = 1))
        assertEquals(expected(unix), VideoDateReader.read(version1LowOnly))
    }

    @Test
    fun nonMp4AndMissingFileReturnNull() {
        val jpg = write("photo.jpg", TestFixtures.jpegWithDimensions(10, 10))
        assertNull(VideoDateReader.read(jpg))
        assertNull(VideoDateReader.read(File(root, "missing.mp4")))
    }

    @Test
    fun resolverPicksReaderByMediaType() {
        val video = write("clip.mp4", TestFixtures.mp4WithMvhd(mp4Seconds))
        val image = write(
            "photo.jpg",
            TestFixtures.jpegWithExifTiff(TestFixtures.tiff(original = "2022:05:10 15:46:43")),
        )

        assertEquals(expected(unix), DateResolver.resolveDateTaken(video, isVideo = true))
        assertEquals(
            LocalDateTime.of(2022, 5, 10, 15, 46, 43),
            DateResolver.resolveDateTaken(image, isVideo = false),
        )
        assertNull(DateResolver.resolveDateTaken(video, isVideo = false))
    }
}
