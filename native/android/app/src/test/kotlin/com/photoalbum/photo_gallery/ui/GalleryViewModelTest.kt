package com.photoalbum.photo_gallery.ui

import android.app.Application
import android.os.Looper
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.ViewModelStore
import androidx.test.core.app.ApplicationProvider
import com.photoalbum.photo_gallery.AppFiles
import com.photoalbum.photo_gallery.TestFixtures
import com.photoalbum.photo_gallery.data.ConfigStore
import com.photoalbum.photo_gallery.data.db.GalleryDatabase
import com.photoalbum.photo_gallery.ui.grid.SortField
import com.photoalbum.photo_gallery.ui.grid.SortMode
import com.photoalbum.photo_gallery.ui.grid.SortOrder
import java.io.File
import java.nio.file.Files
import java.time.LocalDateTime
import java.time.ZoneId
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class GalleryViewModelTest {
    private lateinit var app: Application
    private lateinit var libDir: File
    private var store: ViewModelStore? = null
    private var viewModel: GalleryViewModel? = null

    @Before
    fun setUp() {
        app = ApplicationProvider.getApplicationContext()
        File(app.filesDir, AppFiles.CONFIG_FILE).delete()
        File(app.filesDir, AppFiles.DATABASE_FILE).delete()
        File(app.filesDir, AppFiles.THUMBNAILS_DIR).deleteRecursively()
        libDir = Files.createTempDirectory("viewmodel-lib").toFile()
    }

    @After
    fun tearDown() {
        store?.clear()
        libDir.deleteRecursively()
    }

    private fun millis(y: Int, m: Int, d: Int, h: Int = 12, min: Int = 0): Long =
        LocalDateTime.of(y, m, d, h, min).atZone(ZoneId.systemDefault()).toInstant().toEpochMilli()

    private fun writeLibraryFiles() {
        val dir = File(libDir, "2024").apply { mkdirs() }
        File(dir, "a.jpg").writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:03:04 10:00:00", 300, 200))
        File(dir, "b.jpg").writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:03:05 09:30:00", 400, 200))
        val clipSeconds = millis(2024, 3, 4, 12, 0) / 1000 + 2_082_844_800L
        File(dir, "clip.mp4").writeBytes(TestFixtures.mp4WithMvhd(clipSeconds))
        File(dir, "notes.txt").writeText("skip me")
    }

    private fun configure(showHidden: Boolean = false) {
        val config = ConfigStore(File(app.filesDir, AppFiles.CONFIG_FILE))
        config.saveLibraryPath(libDir.path)
        if (showHidden) config.saveShowHiddenFolders(true)
    }

    private fun database(): GalleryDatabase =
        GalleryDatabase(File(app.filesDir, AppFiles.DATABASE_FILE))

    private fun createViewModel(): GalleryViewModel {
        val newStore = ViewModelStore()
        store = newStore
        val vm = ViewModelProvider(
            newStore,
            ViewModelProvider.AndroidViewModelFactory(app),
        )[GalleryViewModel::class.java]
        viewModel = vm
        return vm
    }

    private fun waitUntil(timeoutMs: Long = 15_000, condition: () -> Boolean) {
        val deadline = System.currentTimeMillis() + timeoutMs
        while (System.currentTimeMillis() < deadline) {
            shadowOf(Looper.getMainLooper()).idle()
            if (condition()) return
            Thread.sleep(20)
        }
        shadowOf(Looper.getMainLooper()).idle()
        assertTrue("Condition not met in ${timeoutMs}ms; state=${viewModel?.state?.value}", condition())
    }

    private fun loadLibrary(vm: GalleryViewModel = createViewModel()) {
        waitUntil {
            val s = vm.state.value
            !s.isLoading && s.configured && s.photos.size == 3
        }
    }

    @Test
    fun loadsLibraryGroupsByDateAndSavesCache() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)

        val state = vm.state.value
        assertEquals(setOf("a.jpg", "b.jpg", "clip.mp4"), state.photos.map { it.name }.toSet())
        assertEquals(listOf("March 2024"), state.sections.map { it.header })
        assertEquals("b.jpg", state.sections.single().photos.first().name)

        val byName = state.photos.associateBy { it.name }
        assertEquals(1.5, byName.getValue("a.jpg").aspectRatio, 0.001)
        assertEquals(millis(2024, 3, 4, 10, 0), byName.getValue("a.jpg").dateTakenMs)
        assertEquals(2.0, byName.getValue("b.jpg").aspectRatio, 0.001)
        assertEquals(millis(2024, 3, 5, 9, 30), byName.getValue("b.jpg").dateTakenMs)
        assertEquals(1.0, byName.getValue("clip.mp4").aspectRatio, 0.001)
        assertEquals(millis(2024, 3, 4, 12, 0), byName.getValue("clip.mp4").dateTakenMs)
        assertTrue(byName.getValue("clip.mp4").isVideo)

        val db = database()
        try {
            val cached = db.loadPhotoCache()
            assertNotNull(cached)
            assertEquals(3, cached!!.size)
        } finally {
            db.close()
        }
    }

    @Test
    fun appliesDateOverridesAndUsesCacheOnNextLaunch() {
        writeLibraryFiles()
        configure()
        val aPath = File(File(libDir, "2024"), "a.jpg").path
        val overrideMs = millis(2022, 1, 15, 12, 0)
        val db = database()
        try {
            db.setDateOverride(aPath, overrideMs)
        } finally {
            db.close()
        }

        val first = createViewModel()
        loadLibrary(first)
        val overridden = first.state.value.photos.single { it.name == "a.jpg" }
        assertEquals(overrideMs, overridden.dateTakenMs)
        first.setZoom(1)
        assertEquals(listOf("March 2024", "January 2022"), first.state.value.sections.map { it.header })
        assertEquals(listOf("a.jpg"), first.state.value.sections[1].photos.map { it.name })

        store!!.clear()
        val second = createViewModel()
        loadLibrary(second)
        val cached = second.state.value.photos.single { it.name == "a.jpg" }
        assertEquals(overrideMs, cached.dateTakenMs)
        assertEquals(1.5, cached.aspectRatio, 0.001)
    }

    @Test
    fun zoomClampsAndRegroupsSections() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)

        vm.setZoom(0)
        assertEquals(listOf("2024"), vm.state.value.sections.map { it.header })
        vm.setZoom(2)
        assertEquals(
            listOf("Tuesday, March 5, 2024", "Monday, March 4, 2024"),
            vm.state.value.sections.map { it.header },
        )
        assertEquals(2, vm.state.value.sections[1].photos.size)
        vm.setZoom(3)
        assertEquals(3, vm.state.value.zoomLevel)
        vm.setZoom(99)
        assertEquals(3, vm.state.value.zoomLevel)
        vm.setZoom(-4)
        assertEquals(0, vm.state.value.zoomLevel)
    }

    @Test
    fun sortChangesTileOrderAndKeepsGroupsByModifiedTime() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)

        vm.setSort(SortMode(SortField.NAME, SortOrder.ASCENDING))
        val nameOrder = vm.state.value.sections.flatMap { it.photos }.map { it.name }
        assertEquals(listOf("a.jpg", "b.jpg", "clip.mp4"), nameOrder)
        // Grouping for non-date sorts uses the file modified time (today).
        assertEquals(1, vm.state.value.sections.size)

        vm.setSort(SortMode(SortField.SIZE, SortOrder.DESCENDING))
        val sizeOrder = vm.state.value.sections.flatMap { it.photos }
        assertEquals(sizeOrder.map { it.sizeBytes }.sortedDescending(), sizeOrder.map { it.sizeBytes })
        assertEquals(SortMode(SortField.SIZE, SortOrder.DESCENDING), vm.state.value.sortMode)
    }

    @Test
    fun hiddenFilesFollowConfig() {
        writeLibraryFiles()
        val hiddenDir = File(libDir, ".hidden").apply { mkdirs() }
        File(hiddenDir, "secret.jpg").writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:03:06 10:00:00", 100, 100))
        configure(showHidden = false)
        val vm = createViewModel()
        loadLibrary(vm)
        assertFalse(vm.state.value.photos.any { it.name == "secret.jpg" })

        store!!.clear()
        configure(showHidden = true)
        val vm2 = createViewModel()
        waitUntil {
            val s = vm2.state.value
            !s.isLoading && s.configured && s.photos.size == 4
        }
        val secret = vm2.state.value.photos.single { it.name == "secret.jpg" }
        assertEquals(".hidden", secret.album)
    }

    @Test
    fun viewerRotatesFavoritesAndDeletesToTrash() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)

        val b = vm.state.value.photos.single { it.name == "b.jpg" }
        vm.openViewer(b)
        val opened = vm.viewer.value!!
        assertEquals(3, opened.photos.size)
        assertEquals(b.path, opened.photos[opened.index].path)

        val beforeVersion = vm.state.value.layoutVersion
        vm.rotateCurrent()
        assertEquals(1, vm.state.value.rotationTurns[b.path])
        assertTrue(vm.state.value.layoutVersion > beforeVersion)
        waitUntil {
            val db = database()
            try {
                db.rotationOverrides()[b.path] == 1
            } finally {
                db.close()
            }
        }

        vm.toggleFavorite(b.path)
        assertTrue(b.path in vm.state.value.favoritePaths)
        waitUntil {
            val db = database()
            try {
                b.path in db.favoritePaths()
            } finally {
                db.close()
            }
        }
        vm.toggleFavorite(b.path)
        assertFalse(b.path in vm.state.value.favoritePaths)

        vm.onViewerPageChanged(2)
        val lastPhoto = vm.viewer.value!!.photos[2]
        vm.deleteCurrentFromViewer()
        waitUntil { vm.state.value.photos.size == 2 && vm.viewer.value?.photos?.size == 2 }
        assertFalse(File(lastPhoto.path).exists())
        val trashDir = File(libDir, ".trash")
        val trashedNames = trashDir.listFiles()!!.map { it.name }
        assertEquals(1, trashedNames.size)
        assertTrue(trashedNames[0].endsWith("_${lastPhoto.name}"))
        assertEquals(1, vm.viewer.value!!.index)
        val db = database()
        try {
            val rows = db.trashItems()
            assertEquals(1, rows.size)
            assertEquals(lastPhoto.path, rows[0].originalPath)
        } finally {
            db.close()
        }

        vm.deleteCurrentFromViewer()
        waitUntil { vm.state.value.photos.size == 1 && vm.viewer.value?.photos?.size == 1 }
        vm.deleteCurrentFromViewer()
        waitUntil { vm.state.value.photos.isEmpty() && vm.viewer.value == null }
        assertEquals(3, trashDir.listFiles()!!.size)
    }

    @Test
    fun viewerRotatesBothWaysAndDateOverrideCanBeSetAndCleared() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)

        val b = vm.state.value.photos.single { it.name == "b.jpg" }
        val originalDate = millis(2024, 3, 5, 9, 30)
        assertEquals(originalDate, b.dateTakenMs)
        vm.openViewer(b)

        vm.rotateCurrent(-1)
        assertEquals(3, vm.state.value.rotationTurns[b.path])
        waitUntil {
            val db = database()
            try {
                db.rotationOverrides()[b.path] == 3
            } finally {
                db.close()
            }
        }
        vm.rotateCurrent(1)
        assertFalse(b.path in vm.state.value.rotationTurns)
        waitUntil {
            val db = database()
            try {
                b.path !in db.rotationOverrides()
            } finally {
                db.close()
            }
        }

        vm.setZoom(1)
        val overrideMs = millis(2022, 1, 15, 0, 0)
        vm.setDateTaken(overrideMs)
        assertEquals(overrideMs, vm.state.value.photos.single { it.name == "b.jpg" }.dateTakenMs)
        assertEquals(overrideMs, vm.viewer.value!!.photos.single { it.name == "b.jpg" }.dateTakenMs)
        assertEquals(overrideMs, vm.state.value.dateOverrides[b.path])
        assertTrue(vm.state.value.sections.any { it.header == "January 2022" })
        waitUntil {
            val db = database()
            try {
                db.dateOverrides()[b.path] == overrideMs
            } finally {
                db.close()
            }
        }

        vm.setDateTaken(null)
        waitUntil {
            vm.state.value.photos.single { it.name == "b.jpg" }.dateTakenMs == originalDate &&
                vm.viewer.value!!.photos.single { it.name == "b.jpg" }.dateTakenMs == originalDate
        }
        assertFalse(b.path in vm.state.value.dateOverrides)
        assertTrue(vm.state.value.sections.none { it.header == "January 2022" })
        waitUntil {
            val db = database()
            try {
                b.path !in db.dateOverrides()
            } finally {
                db.close()
            }
        }
    }

    @Test
    fun notConfiguredLibraryShowsEmptyState() {
        val vm = createViewModel()
        waitUntil { !vm.state.value.isLoading }
        assertFalse(vm.state.value.configured)
        assertTrue(vm.state.value.photos.isEmpty())
    }
}
