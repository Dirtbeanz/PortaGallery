package com.photoalbum.photo_gallery.ui

import android.app.Application
import android.os.Looper
import androidx.lifecycle.ViewModel
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.ViewModelStore
import androidx.test.core.app.ApplicationProvider
import com.photoalbum.photo_gallery.AppFiles
import com.photoalbum.photo_gallery.TestFixtures
import com.photoalbum.photo_gallery.data.ConfigStore
import com.photoalbum.photo_gallery.data.db.GalleryDatabase
import com.photoalbum.photo_gallery.data.model.PhotoItem
import com.photoalbum.photo_gallery.data.scan.Scanner
import com.photoalbum.photo_gallery.ui.grid.SortField
import com.photoalbum.photo_gallery.ui.grid.SortMode
import com.photoalbum.photo_gallery.ui.grid.SortOrder
import com.photoalbum.photo_gallery.ui.library.GalleryTab
import java.io.File
import java.nio.file.Files
import java.time.LocalDateTime
import java.time.ZoneId
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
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

    private fun createViewModelWith(scan: (File, Boolean) -> List<PhotoItem>): GalleryViewModel {
        val newStore = ViewModelStore()
        store = newStore
        val vm = ViewModelProvider(
            newStore,
            object : ViewModelProvider.Factory {
                @Suppress("UNCHECKED_CAST")
                override fun <T : ViewModel> create(modelClass: Class<T>): T = GalleryViewModel(app, scan) as T
            },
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
            !s.isLoading && s.configured && !s.isRescanning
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
    fun cachedStartupShowsCacheThenBackgroundRescanUpdates() {
        writeLibraryFiles()
        configure()
        val first = createViewModel()
        loadLibrary(first)
        store!!.clear()

        val dir = File(libDir, "2024")
        val bPath = File(dir, "b.jpg").path
        val seeded = database()
        try {
            seeded.addFavorite(bPath)
            seeded.saveNotes(bPath, listOf("old"), "gone soon")
        } finally {
            seeded.close()
        }
        File(dir, "b.jpg").delete()
        File(dir, "d.jpg").writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:03:07 08:00:00", 200, 400))

        val started = CountDownLatch(1)
        val gate = CountDownLatch(1)
        val vm = createViewModelWith { root, hidden ->
            started.countDown()
            gate.await(5, TimeUnit.SECONDS)
            Scanner(hidden).scan(root)
        }
        waitUntil { started.count == 0L }
        waitUntil {
            val s = vm.state.value
            !s.isLoading && s.configured && s.isRescanning && s.photos.size == 3
        }
        assertEquals(setOf("a.jpg", "b.jpg", "clip.mp4"), vm.state.value.photos.map { it.name }.toSet())

        gate.countDown()
        waitUntil {
            val s = vm.state.value
            !s.isRescanning && s.photos.size == 3 && s.photos.any { it.name == "d.jpg" }
        }
        assertEquals(setOf("a.jpg", "clip.mp4", "d.jpg"), vm.state.value.photos.map { it.name }.toSet())
        val d = vm.state.value.photos.single { it.name == "d.jpg" }
        assertEquals(0.5, d.aspectRatio, 0.001)
        assertEquals(millis(2024, 3, 7, 8, 0), d.dateTakenMs)
        val db = database()
        try {
            assertEquals(setOf("a.jpg", "clip.mp4", "d.jpg"), db.loadPhotoCache()!!.map { it.name }.toSet())
            assertFalse(bPath in db.favoritePaths())
            assertFalse(bPath in db.allNotes())
        } finally {
            db.close()
        }
    }

    @Test
    fun searchMatchesNameTagsAndComments() {
        writeLibraryFiles()
        configure()
        val dir = File(libDir, "2024")
        val db = database()
        try {
            db.saveNotes(File(dir, "a.jpg").path, listOf("beach", "Family"), "Sunset at the pier")
            db.saveNotes(File(dir, "clip.mp4").path, emptyList(), "Dog running")
        } finally {
            db.close()
        }
        val vm = createViewModel()
        loadLibrary(vm)
        fun names() = vm.state.value.sections.flatMap { it.photos }.map { it.name }
        assertEquals(3, names().size)

        vm.setSearchQuery("beach")
        assertEquals(listOf("a.jpg"), names())
        vm.setSearchQuery("FAMILY")
        assertEquals(listOf("a.jpg"), names())
        vm.setSearchQuery("sunset")
        assertEquals(listOf("a.jpg"), names())
        vm.setSearchQuery("dog")
        assertEquals(listOf("clip.mp4"), names())
        vm.setSearchQuery("b.jpg")
        assertEquals(listOf("b.jpg"), names())
        vm.setSearchQuery("zzz")
        assertTrue(vm.state.value.sections.isEmpty())
        vm.setSearchQuery("")
        assertEquals(3, names().size)
    }

    @Test
    fun favoritesTabShowsOnlyFavorites() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        val b = vm.state.value.photos.single { it.name == "b.jpg" }
        vm.toggleFavorite(b.path)
        vm.setTab(GalleryTab.FAVORITES)

        val sections = vm.state.value.sections
        assertEquals(listOf("Favorites"), sections.map { it.header })
        assertEquals(listOf("b.jpg"), sections.single().photos.map { it.name })
        vm.openViewer(b)
        assertEquals(1, vm.viewer.value!!.photos.size)
        assertEquals(b.path, vm.viewer.value!!.photos[0].path)
        vm.closeViewer()

        vm.toggleFavorite(b.path)
        assertTrue(vm.state.value.sections.isEmpty())
        vm.setTab(GalleryTab.PHOTOS)
        assertEquals(3, vm.state.value.sections.sumOf { it.photos.size })
    }

    @Test
    fun albumsTabListsFoldersAndOpensAlbum() {
        writeLibraryFiles()
        File(libDir, "root.jpg").writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:03:08 10:00:00", 200, 200))
        File(libDir, "Empty Album").mkdirs()
        File(libDir, ".hidden").mkdirs()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)

        vm.setTab(GalleryTab.ALBUMS)
        val albums = vm.state.value.albums
        assertEquals(listOf("2024", "Empty Album", "Photos"), albums.map { it.name })
        assertEquals(mapOf("2024" to 3, "Empty Album" to 0, "Photos" to 1), albums.associate { it.name to it.photoCount })
        assertTrue(albums.single { it.name == "2024" }.coverPhotoPath.startsWith(File(libDir, "2024").path))
        assertTrue(albums.single { it.name == "Empty Album" }.coverPhotoPath.isEmpty())
        assertTrue(vm.state.value.sections.isEmpty())

        vm.openAlbum("2024")
        assertEquals(3, vm.state.value.sections.sumOf { it.photos.size })
        val b = vm.state.value.photos.single { it.name == "b.jpg" }
        vm.openViewer(b)
        assertEquals(3, vm.viewer.value!!.photos.size)
        assertTrue(vm.viewer.value!!.photos.all { it.album == "2024" })
        vm.closeViewer()

        vm.openAlbum("Empty Album")
        assertTrue(vm.state.value.sections.isEmpty())
        vm.closeAlbum()
        assertEquals(null, vm.state.value.albumPath)
        assertTrue(vm.state.value.sections.isEmpty())
    }

    @Test
    fun rescanPicksUpNewFilesInBackground() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        File(File(libDir, "2024"), "new.jpg")
            .writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:03:09 10:00:00", 300, 150))
        vm.rescan()
        waitUntil {
            val s = vm.state.value
            !s.isRescanning && s.photos.size == 4 && s.photos.any { it.name == "new.jpg" }
        }
        assertEquals(2.0, vm.state.value.photos.single { it.name == "new.jpg" }.aspectRatio, 0.001)
    }

    @Test
    fun notConfiguredLibraryShowsEmptyState() {
        val vm = createViewModel()
        waitUntil { !vm.state.value.isLoading }
        assertFalse(vm.state.value.configured)
        assertTrue(vm.state.value.photos.isEmpty())
    }
}
