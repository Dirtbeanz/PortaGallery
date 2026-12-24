package com.photoalbum.photo_gallery.ui

import android.app.Application
import android.net.Uri
import android.os.Looper
import androidx.lifecycle.ViewModel
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.ViewModelStore
import androidx.test.core.app.ApplicationProvider
import com.photoalbum.photo_gallery.AppFiles
import com.photoalbum.photo_gallery.TestFixtures
import com.photoalbum.photo_gallery.data.ConfigStore
import com.photoalbum.photo_gallery.data.db.GalleryDatabase
import com.photoalbum.photo_gallery.data.db.PhotoNote
import com.photoalbum.photo_gallery.data.db.TrashEntry
import com.photoalbum.photo_gallery.data.db.VirtualAlbum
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
        File(app.filesDir, AppFiles.NATIVE_CACHE_FILE).delete()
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

    private fun createRestViewModel(
        downloadDir: File,
        watchIntervalMs: Long = 4000L,
    ): GalleryViewModel {
        val newStore = ViewModelStore()
        store = newStore
        val vm = ViewModelProvider(
            newStore,
            object : ViewModelProvider.Factory {
                @Suppress("UNCHECKED_CAST")
                override fun <T : ViewModel> create(modelClass: Class<T>): T =
                    GalleryViewModel(app, { root, hidden -> Scanner(hidden).scan(root) }, downloadDir, watchIntervalMs) as T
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
        first.setZoom(2)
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
    fun rescanReusesUnchangedSquarePhotoMetadataFromCache() {
        val dir = File(libDir, "2024").apply { mkdirs() }
        val file = File(dir, "square.jpg")
        file.writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:03:05 09:30:00", 200, 200))
        configure()
        val first = createViewModel()
        loadLibrary(first)
        val expectedDate = millis(2024, 3, 5, 9, 30)
        val photo = first.state.value.photos.single()
        assertEquals(expectedDate, photo.dateTakenMs)
        assertEquals(1.0, photo.aspectRatio, 0.001)
        store!!.clear()

        // Same size and modified time, but invalid image bytes. A scan that
        // reads the file would lose the cached capture date.
        val modified = file.lastModified()
        file.writeBytes(ByteArray(file.length().toInt()))
        file.setLastModified(modified)

        val second = createViewModel()
        loadLibrary(second)
        val reused = second.state.value.photos.single()
        assertEquals(expectedDate, reused.dateTakenMs)
        assertEquals(1.0, reused.aspectRatio, 0.001)
    }

    @Test
    fun zoomClampsAndRegroupsSections() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)

        vm.setZoom(0)
        assertEquals(listOf("2024"), vm.state.value.sections.map { it.header })
        vm.setZoom(1)
        assertEquals(listOf("2024"), vm.state.value.sections.map { it.header })
        vm.setZoom(2)
        assertEquals(listOf("March 2024"), vm.state.value.sections.map { it.header })
        assertEquals(3, vm.state.value.sections.single().photos.size)
        vm.setZoom(3)
        assertEquals(
            listOf("Tuesday, March 5, 2024", "Monday, March 4, 2024"),
            vm.state.value.sections.map { it.header },
        )
        assertEquals(2, vm.state.value.sections[1].photos.size)
        vm.setZoom(4)
        assertEquals(4, vm.state.value.zoomLevel)
        assertEquals(
            listOf("Tuesday, March 5, 2024", "Monday, March 4, 2024"),
            vm.state.value.sections.map { it.header },
        )
        vm.setZoom(99)
        assertEquals(4, vm.state.value.zoomLevel)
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

        vm.setZoom(2)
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

    private fun <T> readDb(block: (GalleryDatabase) -> T): T {
        val db = database()
        return try {
            block(db)
        } finally {
            db.close()
        }
    }

    private fun dbNote(path: String): PhotoNote? = readDb { it.allNotes()[path] }
    private fun dbFavorites(): Set<String> = readDb { it.favoritePaths() }
    private fun dbCollections(): List<VirtualAlbum> = readDb { it.virtualAlbums() }
    private fun dbTrash(): List<TrashEntry> = readDb { it.trashItems() }

    @Test
    fun notesSaveAndClearPersistToDatabase() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        val a = vm.state.value.photos.single { it.name == "a.jpg" }

        vm.saveNotes(a.path, listOf(" beach ", "", "beach", "family"), "  Sunset  ")
        waitUntil { vm.state.value.notes[a.path]?.comment == "Sunset" }
        assertEquals(listOf("beach", "family"), vm.state.value.notes[a.path]!!.tags)
        waitUntil { dbNote(a.path)?.comment == "Sunset" }
        assertEquals(listOf("beach", "family"), dbNote(a.path)!!.tags)

        vm.saveNotes(a.path, listOf(" "), "  ")
        waitUntil { a.path !in vm.state.value.notes }
        waitUntil { dbNote(a.path) == null }
    }

    @Test
    fun albumRenameAndDissolveUpdateFilesAndState() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        vm.setTab(GalleryTab.ALBUMS)
        vm.openAlbum("2024")

        vm.renameAlbum("2024", "Trip")
        waitUntil { vm.state.value.albums.any { it.path == "Trip" } && !vm.state.value.isRescanning }
        assertEquals(null, vm.state.value.albumPath)
        assertTrue(File(libDir, "Trip/a.jpg").isFile)
        assertFalse(File(libDir, "2024").exists())
        assertTrue(vm.state.value.photos.all { it.album == "Trip" })

        vm.openAlbum("Trip")
        vm.dissolveAlbum("Trip")
        waitUntil { vm.state.value.albums.none { it.path == "Trip" } && vm.state.value.photos.size == 3 && !vm.state.value.isRescanning }
        assertEquals(null, vm.state.value.albumPath)
        assertFalse(File(libDir, "Trip").exists())
        assertTrue(File(libDir, "a.jpg").isFile)
        assertTrue(vm.state.value.photos.all { it.album == "" })
    }

    @Test
    fun deleteAlbumMovesPhotosToTrashAndRemovesFolder() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        vm.openAlbum("2024")

        vm.deleteAlbum("2024")
        waitUntil {
            val s = vm.state.value
            s.trashItems.size == 3 && s.photos.isEmpty() && !s.isRescanning && s.albumPath == null && s.albums.none { it.path == "2024" }
        }
        assertFalse(File(libDir, "2024").exists())
        assertTrue(vm.state.value.albums.any { it.path == "" && it.photoCount == 0 } || vm.state.value.albums.isEmpty())
        assertEquals(3, dbTrash().size)
        assertTrue(File(libDir, ".trash").listFiles()!!.size == 3)
    }

    @Test
    fun deleteAlbumAlsoMovesNestedAlbumPhotosToTrash() {
        writeLibraryFiles()
        val nested = File(libDir, "2024/Trip").apply { mkdirs() }
        File(nested, "c.jpg").writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:03:06 10:00:00", 200, 200))
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        assertTrue(vm.state.value.photos.any { it.album == "2024/Trip" })

        vm.openAlbum("2024")
        vm.deleteAlbum("2024")
        waitUntil {
            val s = vm.state.value
            s.trashItems.size == 4 && s.photos.isEmpty() && !s.isRescanning
        }
        assertFalse(File(libDir, "2024").exists())
        assertEquals(4, dbTrash().size)
    }

    @Test
    fun rescanKeepsTrashMetadataSoRestoreWorks() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        val a = vm.state.value.photos.single { it.name == "a.jpg" }
        vm.saveNotes(a.path, listOf("x"), "note")
        vm.toggleFavorite(a.path)
        waitUntil { dbNote(a.path) != null && dbFavorites().contains(a.path) }
        vm.enterSelection(a.path)
        vm.deleteSelectedToTrash()
        waitUntil { vm.state.value.trashItems.size == 1 }

        // New view model simulates an app restart while the photo is in trash.
        store?.clear()
        val vm2 = createViewModel()
        loadLibrary(vm2)
        assertEquals("note", vm2.state.value.notes[a.path]?.comment)
        assertTrue(a.path in vm2.state.value.favoritePaths)
        assertNotNull(dbNote(a.path))
        assertTrue(dbFavorites().contains(a.path))

        vm2.restoreTrashItem(vm2.state.value.trashItems.single())
        waitUntil { vm2.state.value.trashItems.isEmpty() && vm2.state.value.photos.size == 3 && !vm2.state.value.isRescanning }
        assertEquals("note", vm2.state.value.notes[a.path]?.comment)
    }

    @Test
    fun collectionsCreateAddRemoveRenameDelete() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        val a = vm.state.value.photos.single { it.name == "a.jpg" }
        val b = vm.state.value.photos.single { it.name == "b.jpg" }

        vm.createCollection("Trip")
        waitUntil { vm.state.value.virtualAlbums.any { it.name == "Trip" } }
        val id = vm.state.value.virtualAlbums.single().id

        vm.addToCollection(id, listOf(a.path, b.path))
        waitUntil { vm.state.value.virtualAlbums.single().count == 2 }

        vm.openCollection(id, "Trip")
        waitUntil { vm.state.value.collectionPaths.size == 2 && vm.state.value.sections.sumOf { it.photos.size } == 2 }
        assertEquals("Trip", vm.state.value.collectionName)
        assertEquals(2, vm.state.value.sections.single().photos.size)

        vm.removeFromCollection(id, listOf(a.path))
        waitUntil { vm.state.value.collectionPaths == setOf(b.path) && vm.state.value.virtualAlbums.single().count == 1 }
        assertEquals(1, vm.state.value.sections.sumOf { it.photos.size })

        vm.renameCollection(id, " Summer ")
        waitUntil { vm.state.value.virtualAlbums.single().name == "Summer" }
        assertEquals("Summer", vm.state.value.collectionName)

        vm.deleteCollection(id)
        waitUntil { vm.state.value.virtualAlbums.isEmpty() && vm.state.value.collectionId == null }
        assertEquals(null, vm.state.value.collectionName)
        assertTrue(dbCollections().isEmpty())
        assertTrue(vm.state.value.sections.isEmpty())
    }

    @Test
    fun selectionSelectAllDeselectAllAndCancel() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        val allPaths = vm.state.value.sections.flatMap { it.photos }.map { it.path }.toSet()
        assertEquals(3, allPaths.size)

        vm.toggleSelectionMode()
        assertTrue(vm.state.value.selectionMode)
        assertTrue(vm.state.value.selectedPaths.isEmpty())
        vm.selectAll()
        assertTrue(vm.state.value.selectionMode)
        assertEquals(allPaths, vm.state.value.selectedPaths)
        vm.deselectAll()
        assertTrue(vm.state.value.selectionMode)
        assertTrue(vm.state.value.selectedPaths.isEmpty())
        vm.toggleSelected(allPaths.first())
        vm.clearSelection()
        assertFalse(vm.state.value.selectionMode)
        assertTrue(vm.state.value.selectedPaths.isEmpty())
    }

    @Test
    fun albumAndCollectionLayoutsPersistInConfig() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        assertEquals("grid", vm.state.value.albumLayout)
        assertEquals("grid", vm.state.value.collectionLayout)

        vm.setAlbumLayout("list")
        vm.setCollectionLayout("list")
        waitUntil {
            val config = ConfigStore(File(app.filesDir, AppFiles.CONFIG_FILE)).load()
            vm.state.value.albumLayout == "list" && vm.state.value.collectionLayout == "list" &&
                config.albumLayout == "list" && config.collectionLayout == "list"
        }
        store!!.clear()
        val vm2 = createViewModel()
        loadLibrary(vm2)
        assertEquals("list", vm2.state.value.albumLayout)
        assertEquals("list", vm2.state.value.collectionLayout)
    }

    @Test
    fun bulkSelectionChangesFavoritesAndCollections() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        val a = vm.state.value.photos.single { it.name == "a.jpg" }
        val b = vm.state.value.photos.single { it.name == "b.jpg" }

        vm.enterSelection(a.path)
        vm.toggleSelected(b.path)
        assertTrue(vm.state.value.selectionMode)
        assertEquals(setOf(a.path, b.path), vm.state.value.selectedPaths)

        vm.setFavoritesSelected(true)
        assertEquals(setOf(a.path, b.path), vm.state.value.favoritePaths)
        waitUntil { dbFavorites() == setOf(a.path, b.path) }
        vm.setFavoritesSelected(false)
        assertTrue(vm.state.value.favoritePaths.isEmpty())
        waitUntil { dbFavorites().isEmpty() }

        vm.createSelectedCollection(" Best ")
        waitUntil { vm.state.value.virtualAlbums.any { it.name == "Best" && it.count == 2 } }
        assertFalse(vm.state.value.selectionMode)
        assertTrue(vm.state.value.selectedPaths.isEmpty())
        val id = vm.state.value.virtualAlbums.single().id

        vm.openCollection(id, "Best")
        waitUntil { vm.state.value.collectionPaths.size == 2 }
        vm.enterSelection(a.path)
        vm.removeSelectedFromCollection()
        waitUntil { vm.state.value.collectionPaths == setOf(b.path) && vm.state.value.virtualAlbums.single().count == 1 }
        assertFalse(vm.state.value.selectionMode)

        vm.closeCollection()
        assertEquals(null, vm.state.value.collectionId)
        assertTrue(vm.state.value.sections.isEmpty())

        vm.enterSelection(b.path)
        vm.moveSelectedToAlbum("Moved")
        waitUntil {
            val s = vm.state.value
            !s.isRescanning && s.photos.single { it.name == "b.jpg" }.album == "Moved" && s.albums.any { it.path == "Moved" }
        }
        assertTrue(File(libDir, "Moved/b.jpg").isFile)
        assertFalse(vm.state.value.selectionMode)

        vm.toggleSelectionMode()
        assertTrue(vm.state.value.selectionMode)
        vm.toggleSelectionMode()
        assertFalse(vm.state.value.selectionMode)
    }

    @Test
    fun bulkDeleteMovesSelectedPhotosToTrash() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        val a = vm.state.value.photos.single { it.name == "a.jpg" }

        vm.enterSelection(a.path)
        vm.toggleSelected(a.path)
        assertTrue(vm.state.value.selectedPaths.isEmpty())
        vm.enterSelection(a.path)
        vm.deleteSelectedToTrash()
        waitUntil {
            val s = vm.state.value
            s.trashItems.size == 1 && s.photos.size == 2 && !s.selectionMode && s.selectedPaths.isEmpty()
        }
        assertFalse(File(File(libDir, "2024"), "a.jpg").exists())
        assertEquals(a.path, vm.state.value.trashItems.single().originalPath)
    }

    @Test
    fun trashRestoreAndEmpty() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        val a = vm.state.value.photos.single { it.name == "a.jpg" }
        val b = vm.state.value.photos.single { it.name == "b.jpg" }

        vm.enterSelection(a.path)
        vm.deleteSelectedToTrash()
        waitUntil { vm.state.value.trashItems.size == 1 }
        val item = vm.state.value.trashItems.single()
        vm.restoreTrashItem(item)
        waitUntil { vm.state.value.trashItems.isEmpty() && vm.state.value.photos.size == 3 && !vm.state.value.isRescanning }
        assertTrue(File(File(libDir, "2024"), "a.jpg").isFile)
        waitUntil { dbTrash().isEmpty() }

        vm.saveNotes(b.path, listOf("x"), "note")
        vm.toggleFavorite(b.path)
        waitUntil { dbNote(b.path) != null && dbFavorites().contains(b.path) }
        vm.enterSelection(b.path)
        vm.deleteSelectedToTrash()
        waitUntil { vm.state.value.trashItems.size == 1 }
        vm.emptyTrash()
        waitUntil {
            val s = vm.state.value
            s.trashItems.isEmpty() && b.path !in s.favoritePaths && b.path !in s.notes
        }
        assertFalse(File(libDir, ".trash").exists())
        waitUntil { dbTrash().isEmpty() && dbNote(b.path) == null && !dbFavorites().contains(b.path) }
        vm.rescan()
        waitUntil { !vm.state.value.isRescanning && vm.state.value.photos.size == 2 }
    }

    @Test
    fun duplicatesScanPreselectsExtrasAndTrashCleanup() {
        writeLibraryFiles()
        val dir = File(libDir, "2024")
        File(dir, "a_copy.jpg").writeBytes(File(dir, "a.jpg").readBytes())
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        assertEquals(4, vm.state.value.photos.size)

        vm.scanDuplicates()
        waitUntil { !vm.state.value.duplicatesScanning && vm.state.value.duplicateGroups.size == 1 }
        val group = vm.state.value.duplicateGroups.single()
        assertEquals(setOf("a.jpg", "a_copy.jpg"), group.map { it.name }.toSet())
        assertEquals(1, vm.state.value.duplicateSelected.size)
        assertEquals(group[1].path, vm.state.value.duplicateSelected.single())

        // Select both copies, then move them to trash.
        vm.toggleDuplicateSelected(group[0].path)
        assertEquals(2, vm.state.value.duplicateSelected.size)
        vm.trashSelectedDuplicates()
        waitUntil {
            val s = vm.state.value
            s.duplicateGroups.isEmpty() && s.duplicateSelected.isEmpty() && s.trashItems.size == 2 && s.photos.size == 2
        }
        assertFalse(File(dir, "a.jpg").exists())
        assertFalse(File(dir, "a_copy.jpg").exists())
        assertEquals(2, dbTrash().size)
        assertEquals("Moved 2 item(s) to trash", vm.state.value.notice)
    }

    @Test
    fun importCopiesFilesToAlbumAndRootWithUniqueNames() {
        writeLibraryFiles()
        configure()
        val downloads = File(app.filesDir, "rest-downloads").apply { mkdirs() }
        val vm = createRestViewModel(downloads)
        loadLibrary(vm)
        val sources = File(libDir.parentFile, "import-src").apply { mkdirs() }
        val src = File(sources, "new.jpg").apply {
            writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:04:05 10:00:00", 320, 240))
        }
        val txt = File(sources, "notes.txt").apply { writeText("skip") }

        var done = -1
        vm.importFiles(listOf(src, txt), "Trip") { done = it }
        waitUntil { done == 1 && vm.state.value.photos.any { it.name == "new.jpg" && it.album == "Trip" } && !vm.state.value.isRescanning }
        assertTrue(File(File(libDir, "Trip"), "new.jpg").isFile)
        assertTrue(src.isFile)

        // Import the same file again: unique name in the same album.
        var second = -1
        vm.importFiles(listOf(src), "Trip") { second = it }
        waitUntil { second == 1 && File(File(libDir, "Trip"), "new_1.jpg").isFile }

        // Import through a content URI into the library root.
        var third = -1
        vm.importUris(app.contentResolver, listOf(Uri.fromFile(src)), null) { third = it }
        waitUntil { third == 1 && File(libDir, "new.jpg").isFile && !vm.state.value.isRescanning }
        assertTrue(File(libDir, "new.jpg").isFile)
        vm.clearNotice()
        assertEquals(null, vm.state.value.notice)
    }

    @Test
    fun exportNeverOverwritesAndBackupReportWritesCsv() {
        writeLibraryFiles()
        configure()
        val downloads = File(app.filesDir, "rest-downloads").apply { mkdirs() }
        val vm = createRestViewModel(downloads)
        loadLibrary(vm)
        val a = vm.state.value.photos.single { it.name == "a.jpg" }

        var first = 0
        vm.exportPhotos(listOf(a.path)) { first = it }
        waitUntil { first == 1 && File(downloads, "a.jpg").isFile }
        var second = 0
        vm.exportPhotos(listOf(a.path)) { second = it }
        waitUntil { second == 1 && File(downloads, "a_1.jpg").isFile }
        assertEquals("Downloaded 1 file(s) to Downloads", vm.state.value.notice)

        var reportDone = false
        vm.exportBackupReport { reportDone = it != null }
        waitUntil { reportDone && vm.state.value.backupReport != null }
        val report = vm.state.value.backupReport!!
        assertEquals(File(downloads, "portagallery_report.csv").path, report.path)
        assertEquals(3, report.summary.total)
        assertEquals(2, report.summary.photos)
        assertEquals(1, report.summary.videos)
        assertTrue(File(report.path).readText().startsWith("path,name,album,type,size_bytes,date_modified"))
        vm.clearBackupReport()
        assertEquals(null, vm.state.value.backupReport)
    }

    @Test
    fun settingsChangeHiddenFoldersLibraryPathAndRebuildThumbnails() {
        writeLibraryFiles()
        val hidden = File(libDir, ".hidden.jpg").apply {
            writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:03:07 10:00:00", 200, 200))
        }
        configure()
        val downloads = File(app.filesDir, "rest-downloads").apply { mkdirs() }
        val vm = createRestViewModel(downloads)
        loadLibrary(vm)
        assertFalse(vm.state.value.showHiddenFolders)
        assertTrue(vm.state.value.photos.none { it.path == hidden.path })

        vm.setShowHiddenFolders(true)
        waitUntil { vm.state.value.showHiddenFolders && vm.state.value.photos.any { it.path == hidden.path } && !vm.state.value.isRescanning }
        assertTrue(ConfigStore(File(app.filesDir, AppFiles.CONFIG_FILE)).load().showHiddenFolders)

        assertFalse(vm.setLibraryPath(""))
        assertFalse(vm.setLibraryPath(File(libDir.parentFile, "missing-dir").path))
        val other = File(libDir.parentFile, "other-lib").apply { mkdirs() }
        File(other, "only.jpg").writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:05:06 10:00:00", 200, 100))
        assertTrue(vm.setLibraryPath(other.path))
        waitUntil {
            val s = vm.state.value
            s.libraryPath == other.path && !s.isRescanning && s.photos.size == 1 && s.photos.single().name == "only.jpg"
        }
        assertEquals(other.path, ConfigStore(File(app.filesDir, AppFiles.CONFIG_FILE)).load().libraryPath)

        val thumbs = File(app.filesDir, AppFiles.THUMBNAILS_DIR).apply { mkdirs() }
        val cached = File(thumbs, "dummy.jpg").apply { writeText("x") }
        var removed = -1
        vm.rebuildThumbnails { removed = it }
        waitUntil { removed >= 1 && !cached.exists() }
        assertTrue(vm.state.value.thumbnailVersion >= 1)
        assertEquals("Cleared $removed cached preview(s)", vm.state.value.notice)
    }

    @Test
    fun driveMissingBannerAndAutoRescanWhenFolderReturns() {
        writeLibraryFiles()
        configure()
        val downloads = File(app.filesDir, "rest-downloads").apply { mkdirs() }
        val vm = createRestViewModel(downloads, watchIntervalMs = 50L)
        loadLibrary(vm)
        val saved = File(libDir, "keep.jpg").apply { writeText("will be deleted") }
        assertTrue(saved.exists())

        libDir.deleteRecursively()
        vm.rescan()
        waitUntil { vm.state.value.driveMissing && !vm.state.value.isRescanning }
        // The listing stays on screen while the drive is away.
        assertEquals(3, vm.state.value.photos.size)

        File(libDir, "2024").mkdirs()
        File(File(libDir, "2024"), "back.jpg")
            .writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:06:07 10:00:00", 300, 200))
        waitUntil {
            val s = vm.state.value
            !s.driveMissing && !s.isRescanning && s.photos.size == 1 && s.photos.single().name == "back.jpg"
        }
    }

    @Test
    fun diagnosticLogAndMapPointsWorkEndToEnd() {
        writeLibraryFiles()
        val dir = File(libDir, "2024")
        File(dir, "gps.jpg").writeBytes(TestFixtures.jpegWithMetadata(lat = 48.8566, lon = 2.3522))
        configure()
        val downloads = File(app.filesDir, "rest-downloads").apply { mkdirs() }
        val vm = createRestViewModel(downloads)
        loadLibrary(vm)

        val logPath = vm.logPath
        assertNotNull(logPath)
        waitUntil { File(logPath!!).readText().contains("SCAN library=${libDir.path}") }
        var copied: File? = null
        vm.copyLogToDownloads { copied = it }
        waitUntil { copied != null && File(downloads, File(logPath!!).name).isFile }

        vm.loadMapPoints()
        waitUntil { !vm.state.value.mapScanning && vm.state.value.mapPoints.size == 1 }
        val point = vm.state.value.mapPoints.single()
        assertEquals("gps.jpg", point.photo.name)
        assertEquals(48.8566, point.lat, 0.01)
        assertEquals(2.3522, point.lon, 0.01)

        // Map opens the viewer even when the current tab has no grid sections.
        vm.setTab(GalleryTab.ALBUMS)
        assertTrue(vm.state.value.sections.isEmpty())
        vm.openViewer(point.photo)
        assertEquals("gps.jpg", vm.viewer.value!!.photos[vm.viewer.value!!.index].name)
    }

    @Test
    fun mapAndDuplicateScansReuseCacheForUnchangedFiles() {
        writeLibraryFiles()
        val dir = File(libDir, "2024")
        val gpsFile = File(dir, "gps.jpg")
        gpsFile.writeBytes(TestFixtures.jpegWithMetadata(lat = 48.8566, lon = 2.3522))
        val aFile = File(dir, "a.jpg")
        val aCopyFile = File(dir, "a_copy.jpg")
        aCopyFile.writeBytes(aFile.readBytes())
        configure()
        val vm = createViewModel()
        loadLibrary(vm)

        vm.loadMapPoints()
        waitUntil { !vm.state.value.mapScanning && vm.state.value.mapPoints.size == 1 }
        assertEquals(48.8566, vm.state.value.mapPoints.single().lat, 0.01)

        vm.scanDuplicates()
        waitUntil { !vm.state.value.duplicatesScanning && vm.state.value.duplicateGroups.size == 1 }
        val firstGroup = vm.state.value.duplicateGroups.single()
        assertEquals(setOf("a.jpg", "a_copy.jpg"), firstGroup.map { it.name }.toSet())

        // Change bytes in place without changing size or modified time. A new
        // file read would lose the GPS point and split the duplicates.
        fun overwriteKeepingStamp(file: File, fill: Byte) {
            val size = file.length().toInt()
            val modified = file.lastModified()
            file.writeBytes(ByteArray(size) { fill })
            file.setLastModified(modified)
        }
        overwriteKeepingStamp(gpsFile, 0)
        overwriteKeepingStamp(aFile, 0)
        overwriteKeepingStamp(aCopyFile, 1)

        vm.loadMapPoints()
        waitUntil { !vm.state.value.mapScanning && vm.state.value.mapPoints.size == 1 }
        assertEquals("gps.jpg", vm.state.value.mapPoints.single().photo.name)
        assertEquals(48.8566, vm.state.value.mapPoints.single().lat, 0.01)

        // A new scan must clear the old groups before returning cached groups.
        vm.scanDuplicates()
        waitUntil { !vm.state.value.duplicatesScanning && vm.state.value.duplicateGroups.size == 1 }
        assertEquals(
            setOf("a.jpg", "a_copy.jpg"),
            vm.state.value.duplicateGroups.single().map { it.name }.toSet(),
        )
    }

    @Test
    fun mapPointsPersistInNativeCacheAcrossRestart() {
        writeLibraryFiles()
        val dir = File(libDir, "2024")
        val gpsFile = File(dir, "gps.jpg")
        gpsFile.writeBytes(TestFixtures.jpegWithMetadata(lat = 48.8566, lon = 2.3522))
        configure()
        val first = createViewModel()
        loadLibrary(first)
        first.loadMapPoints()
        waitUntil { !first.state.value.mapScanning && first.state.value.mapPoints.size == 1 }
        assertEquals(48.8566, first.state.value.mapPoints.single().lat, 0.01)
        assertTrue(File(app.filesDir, AppFiles.NATIVE_CACHE_FILE).isFile)

        // Destroy the view model and break the photo bytes without changing size
        // or modified time. A fresh file read would lose the GPS point.
        store?.clear()
        val size = gpsFile.length().toInt()
        val modified = gpsFile.lastModified()
        gpsFile.writeBytes(ByteArray(size) { 0 })
        gpsFile.setLastModified(modified)

        val second = createViewModel()
        loadLibrary(second)
        second.loadMapPoints()
        waitUntil { !second.state.value.mapScanning && second.state.value.mapPoints.size == 1 }
        assertEquals("gps.jpg", second.state.value.mapPoints.single().photo.name)
        assertEquals(48.8566, second.state.value.mapPoints.single().lat, 0.01)
        assertEquals(2.3522, second.state.value.mapPoints.single().lon, 0.01)
    }

    @Test
    fun moveToAlbumKeepsMetadataWithThePhoto() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        val a = vm.state.value.photos.single { it.name == "a.jpg" }
        vm.saveNotes(a.path, listOf("keep"), "note")
        vm.toggleFavorite(a.path)
        vm.createCollection("Trip")
        waitUntil { vm.state.value.virtualAlbums.any { it.name == "Trip" } && dbNote(a.path) != null && dbFavorites().contains(a.path) }
        val collectionId = vm.state.value.virtualAlbums.single().id
        vm.addToCollection(collectionId, listOf(a.path))
        waitUntil { vm.state.value.virtualAlbums.single().count == 1 }
        readDb { it.setRotationOverride(a.path, 2) }
        // Restart so the rotation override is loaded into state.
        store?.clear()
        val vm2 = createViewModel()
        loadLibrary(vm2)
        assertEquals(2, vm2.state.value.rotationTurns[a.path])

        vm2.enterSelection(a.path)
        vm2.moveSelectedToAlbum("Moved")
        val newPath = File(File(libDir, "Moved"), "a.jpg").path
        waitUntil {
            val s = vm2.state.value
            !s.isRescanning && s.photos.any { it.path == newPath } && s.notes.containsKey(newPath) &&
                newPath in s.favoritePaths && s.rotationTurns[newPath] == 2
        }
        assertEquals("note", vm2.state.value.notes[newPath]?.comment)
        assertEquals(listOf("keep"), vm2.state.value.notes[newPath]?.tags)
        assertEquals("note", dbNote(newPath)?.comment)
        assertEquals(null, dbNote(a.path))
        assertTrue(dbFavorites().contains(newPath))
        assertFalse(dbFavorites().contains(a.path))
        assertEquals(2, readDb { it.rotationOverrides()[newPath] })
        assertEquals(setOf(newPath), readDb { it.virtualAlbumItems(collectionId) })
    }

    @Test
    fun albumRenameAndDissolveKeepMetadata() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        val a = vm.state.value.photos.single { it.name == "a.jpg" }
        vm.saveNotes(a.path, listOf("tag"), "comment")
        vm.toggleFavorite(a.path)
        waitUntil { dbNote(a.path) != null && dbFavorites().contains(a.path) }

        vm.renameAlbum("2024", "Trip")
        val renamed = File(File(libDir, "Trip"), "a.jpg").path
        waitUntil {
            val s = vm.state.value
            !s.isRescanning && s.photos.any { it.path == renamed } && s.notes.containsKey(renamed)
        }
        assertEquals("comment", vm.state.value.notes[renamed]?.comment)
        assertTrue(renamed in vm.state.value.favoritePaths)
        assertEquals("comment", dbNote(renamed)?.comment)
        assertTrue(dbFavorites().contains(renamed))

        vm.dissolveAlbum("Trip")
        val atRoot = File(libDir, "a.jpg").path
        waitUntil {
            val s = vm.state.value
            !s.isRescanning && s.photos.any { it.path == atRoot } && s.notes.containsKey(atRoot)
        }
        assertEquals("comment", vm.state.value.notes[atRoot]?.comment)
        assertTrue(atRoot in vm.state.value.favoritePaths)
        assertEquals("comment", dbNote(atRoot)?.comment)
    }

    @Test
    fun restoreWithNameClashMovesMetadataAndHiddenToggleKeepsMetadata() {
        writeLibraryFiles()
        configure()
        val vm = createViewModel()
        loadLibrary(vm)
        val a = vm.state.value.photos.single { it.name == "a.jpg" }
        vm.saveNotes(a.path, listOf("x"), "note")
        vm.toggleFavorite(a.path)
        waitUntil { dbNote(a.path) != null && dbFavorites().contains(a.path) }
        vm.enterSelection(a.path)
        vm.deleteSelectedToTrash()
        waitUntil { vm.state.value.trashItems.size == 1 }
        // A new file takes the original name before restore.
        File(File(libDir, "2024"), "a.jpg")
            .writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:03:08 10:00:00", 300, 200))
        val item = vm.state.value.trashItems.single()
        vm.restoreTrashItem(item)
        val restored = File(File(libDir, "2024"), "a_1.jpg").path
        waitUntil {
            val s = vm.state.value
            !s.isRescanning && s.trashItems.isEmpty() && s.notes.containsKey(restored) && restored in s.favoritePaths
        }
        assertEquals("note", vm.state.value.notes[restored]?.comment)
        assertEquals("note", dbNote(restored)?.comment)
        assertEquals(null, dbNote(a.path))

        // Hidden folders on, favorite a hidden file, then hide again: metadata stays.
        val hidden = File(libDir, ".secret.jpg").apply {
            writeBytes(TestFixtures.jpegWithDateAndDimensions("2024:03:09 10:00:00", 200, 200))
        }
        vm.setShowHiddenFolders(true)
        waitUntil { !vm.state.value.isRescanning && vm.state.value.photos.any { it.path == hidden.path } }
        vm.toggleFavorite(hidden.path)
        vm.saveNotes(hidden.path, listOf("h"), "hidden note")
        waitUntil { dbNote(hidden.path) != null && dbFavorites().contains(hidden.path) }
        vm.setShowHiddenFolders(false)
        waitUntil { !vm.state.value.isRescanning && vm.state.value.photos.none { it.path == hidden.path } }
        assertTrue(dbFavorites().contains(hidden.path))
        assertEquals("hidden note", dbNote(hidden.path)?.comment)
        assertTrue(hidden.path in vm.state.value.favoritePaths)
    }
}
