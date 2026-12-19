package com.photoalbum.photo_gallery.data.report

import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File
import java.nio.file.Files
import java.time.LocalDateTime
import java.time.ZoneOffset
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

class BackupReportTest {
    private lateinit var root: File

    @Before
    fun setUp() {
        root = Files.createTempDirectory("report").toFile()
    }

    @After
    fun tearDown() {
        root.deleteRecursively()
    }

    private fun photo(name: String, album: String, size: Long, video: Boolean = false) = PhotoItem(
        path = "/lib/$album/$name",
        name = name,
        album = album,
        sizeBytes = size,
        modifiedAtMs = LocalDateTime.of(2024, 3, 4, 10, 0)
            .toInstant(ZoneOffset.UTC).toEpochMilli(),
        isVideo = video,
    )

    @Test
    fun csvHasFlutterColumnsEscapingAndIsoDates() {
        val photos = listOf(
            photo("a \"quoted\".jpg", "Trip", 1024),
            PhotoItem("/lib/clip.mp4", "clip.mp4", "", 2048, 0L, true),
        )
        val lines = BackupReport.csv(photos, ZoneOffset.UTC).split("\n")
        assertEquals(3, lines.size)
        assertEquals("path,name,album,type,size_bytes,date_modified", lines[0])
        assertEquals(
            "\"/lib/Trip/a \"\"quoted\"\".jpg\",\"a \"\"quoted\"\".jpg\",\"Trip\",photo,1024,2024-03-04T10:00:00",
            lines[1],
        )
        assertEquals("\"/lib/clip.mp4\",\"clip.mp4\",\"Photos\",video,2048,1970-01-01T00:00:00", lines[2])
    }

    @Test
    fun summaryCountsPhotosVideosBytesAndAlbums() {
        val s = BackupReport.summary(
            listOf(
                photo("a.jpg", "Trip", 100),
                photo("b.jpg", "Trip", 200),
                photo("c.jpg", "", 300),
                photo("v.mp4", "", 400, video = true),
            ),
        )
        assertEquals(4, s.total)
        assertEquals(3, s.photos)
        assertEquals(1, s.videos)
        assertEquals(1000L, s.totalBytes)
        assertEquals(listOf("Photos" to 2, "Trip" to 2), s.albums)
    }

    @Test
    fun writeCreatesFoldersAndFile() {
        val target = File(root, "out/portagallery_report.csv")
        BackupReport.write(listOf(photo("a.jpg", "", 5)), target, ZoneOffset.UTC)
        assertTrue(target.isFile)
        assertTrue(target.readText().startsWith(BackupReport.HEADER))
    }
}
