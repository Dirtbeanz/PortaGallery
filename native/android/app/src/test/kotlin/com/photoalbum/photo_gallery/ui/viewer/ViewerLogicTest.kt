package com.photoalbum.photo_gallery.ui.viewer

import com.photoalbum.photo_gallery.data.db.PhotoNote
import com.photoalbum.photo_gallery.data.metadata.PhotoMetadata
import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.time.LocalDate
import java.time.LocalDateTime
import java.time.ZoneId
import java.time.ZoneOffset
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class ViewerLogicTest {
    private fun photo(
        name: String = "a.jpg",
        size: Long = 1536,
        dateTaken: Long? = null,
        video: Boolean = false,
    ) = PhotoItem(
        path = "/lib/$name",
        name = name,
        album = "",
        sizeBytes = size,
        modifiedAtMs = 1_700_000_000_000L,
        isVideo = video,
        aspectRatio = 1.5,
        dateTakenMs = dateTaken,
    )

    @Test
    fun notesTagsSplitTrimDropEmptyAndDeduplicate() {
        assertEquals(emptyList<String>(), NotesEdit.parseTags(""))
        assertEquals(emptyList<String>(), NotesEdit.parseTags(" , ,, "))
        assertEquals(listOf("beach", "family", "2024"), NotesEdit.parseTags(" beach , family,, 2024 , beach "))
        assertEquals(listOf("a b"), NotesEdit.parseTags("a b"))
    }

    @Test
    fun preloadTargetsArePreviousAndNextInsideBounds() {
        assertEquals(listOf(1), NeighborPlanner.preloadTargets(0, 3))
        assertEquals(listOf(0, 2), NeighborPlanner.preloadTargets(1, 3))
        assertEquals(listOf(1), NeighborPlanner.preloadTargets(2, 3))
        assertEquals(emptyList<Int>(), NeighborPlanner.preloadTargets(0, 1))
        assertEquals(emptyList<Int>(), NeighborPlanner.preloadTargets(0, 0))
        assertEquals(emptyList<Int>(), NeighborPlanner.preloadTargets(-1, 3))
        assertEquals(emptyList<Int>(), NeighborPlanner.preloadTargets(3, 3))
    }

    @Test
    fun rotationNormalizesAndStepsBothWays() {
        assertEquals(0, ViewerRotation.normalize(0))
        assertEquals(3, ViewerRotation.normalize(-1))
        assertEquals(1, ViewerRotation.normalize(5))
        assertEquals(1, ViewerRotation.step(0, 1))
        assertEquals(0, ViewerRotation.step(1, 3))
        assertEquals(0, ViewerRotation.step(3, 1))
        assertEquals(3, ViewerRotation.step(0, -1))
        assertEquals(2, ViewerRotation.step(3, -1))
        assertEquals(3, ViewerRotation.step(0, -5))
    }

    @Test
    fun oddTurnsSwapDisplayRatio() {
        assertEquals(1.5, ViewerRotation.displayRatio(1.5, 0), 0.0001)
        assertEquals(1.0 / 1.5, ViewerRotation.displayRatio(1.5, 1), 0.0001)
        assertEquals(1.5, ViewerRotation.displayRatio(1.5, 2), 0.0001)
        assertEquals(1.0 / 1.5, ViewerRotation.displayRatio(1.5, 3), 0.0001)
        assertEquals(2.0, ViewerRotation.displayRatio(0.5, 1), 0.0001)
        assertEquals(1.0, ViewerRotation.displayRatio(0.0, 0), 0.0001)
    }

    @Test
    fun zoomClampsScaleAndPan() {
        assertEquals(1f, ViewerZoom.clampScale(0.5f))
        assertEquals(5f, ViewerZoom.clampScale(9f))
        assertEquals(1f, ViewerZoom.clampScale(Float.NaN))

        val zoomed = ViewerZoom.transform(ZoomState(), 2f, 0f, 0f, 400f, 200f)
        assertEquals(2f, zoomed.scale)
        assertEquals(0f, zoomed.offsetX)

        val panned = ViewerZoom.transform(zoomed, 1f, 500f, -500f, 400f, 200f)
        assertEquals(200f, panned.offsetX, 0.001f)
        assertEquals(-100f, panned.offsetY, 0.001f)

        val unzoomedPan = ViewerZoom.transform(ZoomState(), 1f, 50f, 50f, 400f, 200f)
        assertEquals(0f, unzoomedPan.offsetX)
        assertEquals(0f, unzoomedPan.offsetY)
        assertFalse(ViewerZoom.isZoomed(ZoomState()))
        assertTrue(ViewerZoom.isZoomed(zoomed))
        assertEquals(ZoomState(), ViewerZoom.reset())
    }

    @Test
    fun viewIndexAfterDeleteClampsOrCloses() {
        assertEquals(0, ViewerIndex.afterDelete(0, 2))
        assertEquals(1, ViewerIndex.afterDelete(1, 2))
        assertEquals(1, ViewerIndex.afterDelete(5, 2))
        assertNull(ViewerIndex.afterDelete(0, 0))
    }

    @Test
    fun datePickerMillisConvertsBetweenUtcAndLocalDay() {
        val zone = ZoneId.of("Europe/Paris")
        val utcDay = LocalDate.of(2024, 3, 4).atStartOfDay(ZoneOffset.UTC).toInstant().toEpochMilli()
        val local = DateEdit.fromPickerMillis(utcDay, zone)
        assertEquals(LocalDate.of(2024, 3, 4).atStartOfDay(zone).toInstant().toEpochMilli(), local)
        assertEquals(utcDay, DateEdit.toPickerMillis(local, zone))
    }

    @Test
    fun sizeLabelsMatchFlutter() {
        assertEquals("0 B", PhotoInfo.sizeLabel(0))
        assertEquals("512 B", PhotoInfo.sizeLabel(512))
        assertEquals("1.0 KB", PhotoInfo.sizeLabel(1024))
        assertEquals("1.5 KB", PhotoInfo.sizeLabel(1536))
        assertEquals("1.0 MB", PhotoInfo.sizeLabel(1024L * 1024))
        assertEquals("1.5 MB", PhotoInfo.sizeLabel(1572864))
        assertEquals("1.50 GB", PhotoInfo.sizeLabel(1610612736))
    }

    @Test
    fun infoRowsShowPhotoFieldsAndExif() {
        val dateMs = LocalDateTime.of(2024, 3, 4, 10, 5)
            .atZone(ZoneId.systemDefault()).toInstant().toEpochMilli()
        assertEquals("2024-03-04 10:05", PhotoInfo.formatDateTime(dateMs))

        val meta = PhotoMetadata(
            width = 600,
            height = 400,
            dateTaken = LocalDateTime.of(2024, 3, 4, 10, 0),
            cameraMake = "TestCam",
            cameraModel = "Model X",
            iso = "400",
            aperture = "f/2.8",
            shutterSpeed = "1/250 s",
            focalLength = "50 mm",
            gpsLatitude = 48.8566,
            gpsLongitude = 2.3522,
        )
        val rows = PhotoInfo.rows(photo(size = 1572864, dateTaken = dateMs), favorite = true, meta = meta)
        val map = rows.associate { it.label to it.value }
        assertEquals("a.jpg", map["Name"])
        assertEquals("Photos", map["Album"])
        assertEquals("Photo", map["Type"])
        assertEquals("1.5 MB", map["Size"])
        assertEquals("600 × 400", map["Dimensions"])
        assertEquals("2024-03-04 10:05", map["Date taken"])
        assertEquals("TestCam Model X", map["Camera"])
        assertEquals("400", map["ISO"])
        assertEquals("f/2.8", map["Aperture"])
        assertEquals("1/250 s", map["Shutter"])
        assertEquals("50 mm", map["Focal length"])
        assertEquals("48.85660, 2.35220", map["Location"])
        assertEquals("/lib/a.jpg", map["Path"])
        assertEquals("Yes", map["Favorite"])

        val withNotes = PhotoInfo.rows(
            photo(),
            favorite = false,
            notes = PhotoNote(tags = listOf("beach", "Family"), comment = "Sunset at the pier"),
        ).associate { it.label to it.value }
        assertEquals("beach, Family", withNotes["Tags"])
        assertEquals("Sunset at the pier", withNotes["Comment"])
        val noNotes = PhotoInfo.rows(photo(), favorite = false, notes = PhotoNote(emptyList(), "")).associate { it.label to it.value }
        assertFalse("Tags" in noNotes)
        assertFalse("Comment" in noNotes)

        val videoRows = PhotoInfo.rows(photo("clip.mp4", video = true), favorite = false, meta = PhotoMetadata())
            .associate { it.label to it.value }
        assertEquals("Video", videoRows["Type"])
        assertEquals("Unknown", videoRows["Date taken"])
        assertEquals("Unknown", videoRows["Dimensions"])
        assertEquals("No", videoRows["Favorite"])
        assertFalse("Camera" in videoRows)
        assertFalse("Location" in videoRows)
    }
}
