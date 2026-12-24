package com.photoalbum.photo_gallery.ui

import android.app.Application
import android.content.ContentResolver
import android.net.Uri
import android.os.Environment
import android.os.Handler
import android.os.Looper
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.photoalbum.photo_gallery.AppFiles
import com.photoalbum.photo_gallery.data.ConfigStore
import com.photoalbum.photo_gallery.data.GalleryConfig
import com.photoalbum.photo_gallery.data.cache.NativeCache
import com.photoalbum.photo_gallery.data.cache.NativeCacheEntry
import com.photoalbum.photo_gallery.data.db.CachedPhotoEntry
import com.photoalbum.photo_gallery.data.db.GalleryDatabase
import com.photoalbum.photo_gallery.data.db.PhotoNote
import com.photoalbum.photo_gallery.data.db.TrashEntry
import com.photoalbum.photo_gallery.data.db.VirtualAlbum
import com.photoalbum.photo_gallery.data.diagnostics.DiagnosticLog
import com.photoalbum.photo_gallery.data.duplicates.DuplicateFinder
import com.photoalbum.photo_gallery.data.metadata.DateResolver
import com.photoalbum.photo_gallery.data.metadata.GeoPoint
import com.photoalbum.photo_gallery.data.metadata.GpsReader
import com.photoalbum.photo_gallery.data.metadata.JpegInspector
import com.photoalbum.photo_gallery.data.model.PhotoItem
import com.photoalbum.photo_gallery.data.organize.LibraryOps
import com.photoalbum.photo_gallery.data.report.BackupReport
import com.photoalbum.photo_gallery.data.scan.MediaTypes
import com.photoalbum.photo_gallery.data.scan.Scanner
import com.photoalbum.photo_gallery.data.thumb.ThumbnailCache
import com.photoalbum.photo_gallery.data.transfer.PhotoTransfer
import com.photoalbum.photo_gallery.data.trash.TrashManager
import com.photoalbum.photo_gallery.platform.AndroidImporter
import com.photoalbum.photo_gallery.platform.AndroidThumbnailGenerator
import com.photoalbum.photo_gallery.ui.grid.DateGrouper
import com.photoalbum.photo_gallery.ui.grid.DateSection
import com.photoalbum.photo_gallery.ui.grid.PhotoSorter
import com.photoalbum.photo_gallery.ui.grid.SortMode
import com.photoalbum.photo_gallery.ui.grid.ThumbnailLoader
import com.photoalbum.photo_gallery.ui.grid.ZoomLevels
import com.photoalbum.photo_gallery.ui.library.Album
import com.photoalbum.photo_gallery.ui.library.AlbumBuilder
import com.photoalbum.photo_gallery.ui.library.GalleryTab
import com.photoalbum.photo_gallery.ui.library.LibrarySearch
import com.photoalbum.photo_gallery.ui.map.MapProjection
import com.photoalbum.photo_gallery.ui.map.ScreenPoint
import com.photoalbum.photo_gallery.ui.viewer.ViewerIndex
import com.photoalbum.photo_gallery.ui.viewer.ViewerRotation
import java.io.File
import java.nio.file.Files
import java.time.ZoneId
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

data class GalleryUiState(
    val isLoading: Boolean = true,
    val isRescanning: Boolean = false,
    val configured: Boolean = false,
    val photos: List<PhotoItem> = emptyList(),
    val sortMode: SortMode = SortMode(),
    val zoomLevel: Int = ZoomLevels.DEFAULT,
    val sections: List<DateSection> = emptyList(),
    val layoutVersion: Int = 0,
    val libraryPath: String? = null,
    val rotationTurns: Map<String, Int> = emptyMap(),
    val favoritePaths: Set<String> = emptySet(),
    val dateOverrides: Map<String, Long> = emptyMap(),
    val notes: Map<String, PhotoNote> = emptyMap(),
    val tab: GalleryTab = GalleryTab.PHOTOS,
    val searchQuery: String = "",
    val albums: List<Album> = emptyList(),
    val albumPath: String? = null,
    val topLevelFolders: List<String> = emptyList(),
    val virtualAlbums: List<VirtualAlbum> = emptyList(),
    val collectionId: Long? = null,
    val collectionName: String? = null,
    val collectionPaths: Set<String> = emptySet(),
    val trashItems: List<TrashEntry> = emptyList(),
    val selectionMode: Boolean = false,
    val selectedPaths: Set<String> = emptySet(),
    val showHiddenFolders: Boolean = false,
    val albumLayout: String = "grid",
    val collectionLayout: String = "grid",
    val themeMode: ThemeMode = ThemeMode.System,
    val accentColor: AccentColor = AccentColor.Blue,
    val driveMissing: Boolean = false,
    val duplicateGroups: List<List<PhotoItem>> = emptyList(),
    val duplicatesScanning: Boolean = false,
    val duplicatesScanned: Int = 0,
    val duplicatesTotal: Int = 0,
    val duplicateSelected: Set<String> = emptySet(),
    val mapPoints: List<MapPhoto> = emptyList(),
    val mapScanning: Boolean = false,
    val mapScanned: Int = 0,
    val mapTotal: Int = 0,
    val backupReport: BackupReportState? = null,
    val notice: String? = null,
    val thumbnailVersion: Int = 0,
)

/** Open viewer: the photo list in grid order plus the current index. */
data class ViewerUiState(val photos: List<PhotoItem>, val index: Int)

/** A photo with EXIF GPS location for the map screen. */
data class MapPhoto(val photo: PhotoItem, val lat: Double, val lon: Double) {
    val norm: ScreenPoint = MapProjection.projectNormalized(lat, lon)
}

private data class GpsCacheEntry(val sizeBytes: Long, val modifiedAtMs: Long, val point: GeoPoint?)
private data class SignatureCacheEntry(val sizeBytes: Long, val modifiedAtMs: Long, val signature: String)

/** Result of writing the CSV backup report. */
data class BackupReportState(val path: String, val summary: BackupReport.Summary)

/** Grid screen state: library scan, groups, sort, zoom, tabs, search and albums. */
class GalleryViewModel @JvmOverloads constructor(
    app: Application,
    private val scanLibrary: (File, Boolean) -> List<PhotoItem> = { root, hidden ->
        Scanner(hidden).scan(root)
    },
    private val downloadDir: File =
        app.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS) ?: File(app.filesDir, "Downloads"),
    private val watchIntervalMs: Long = 4000L,
) : AndroidViewModel(app) {
    private val mainHandler = Handler(Looper.getMainLooper())
    private val configStore = ConfigStore(File(app.filesDir, AppFiles.CONFIG_FILE))
    private val database = GalleryDatabase(File(app.filesDir, AppFiles.DATABASE_FILE))
    private val diagnostics = DiagnosticLog(File(app.filesDir, "logs"))
    private val thumbnailCache = ThumbnailCache(
        File(app.filesDir, AppFiles.THUMBNAILS_DIR),
        AndroidThumbnailGenerator(),
    )
    private var loader: ThumbnailLoader = newLoader()
    private val rescanMutex = Mutex()
    private val cacheLock = Any()
    private val gpsCache = HashMap<String, GpsCacheEntry>()
    private val signatureCache = HashMap<String, SignatureCacheEntry>()
    private val nativeCache = NativeCache(File(app.filesDir, AppFiles.NATIVE_CACHE_FILE))
    private var mapJob: Job? = null

    @Volatile
    private var mapScanToken = 0

    val logPath: String?
        get() = diagnostics.logPath

    val configFilePath: String = File(app.filesDir, AppFiles.CONFIG_FILE).path

    @Volatile
    private var showHiddenFolders = false

    private val _state = MutableStateFlow(GalleryUiState())
    val state: StateFlow<GalleryUiState> = _state.asStateFlow()

    private val _thumbnails = MutableStateFlow<Map<String, File>>(emptyMap())
    val thumbnails: StateFlow<Map<String, File>> = _thumbnails.asStateFlow()

    private val _viewer = MutableStateFlow<ViewerUiState?>(null)
    val viewer: StateFlow<ViewerUiState?> = _viewer.asStateFlow()

    private fun newLoader(): ThumbnailLoader =
        ThumbnailLoader(maxWorkers = ThumbnailCache.MAX_CONCURRENT) { photo ->
            val trusted = photo.aspectRatio.takeIf { it > 0.0 && it != 1.0 }
            thumbnailCache.get(photo, trustedRatio = trusted)
        }.also { created ->
            created.onReady = { photo, file ->
                // A generated thumbnail gives the real aspect ratio for tiles
                // that still use the 1.0 placeholder.
                val ratio = if (photo.aspectRatio == 1.0) {
                    JpegInspector.readDimensions(file)
                        ?.let { it.width.toDouble() / it.height }
                        ?.takeIf { it > 0.0 }
                } else {
                    null
                }
                mainHandler.post {
                    if (ratio != null) updatePhotoAspect(photo.path, ratio)
                    _thumbnails.update { it + (photo.path to file) }
                }
            }
            created.onFailed = { _ -> }
        }

    init {
        diagnostics.start()
        diagnostics.log("APP START")
        viewModelScope.launch(Dispatchers.IO) { loadLibrary() }
        startDriveWatcher()
    }

    private suspend fun loadLibrary() = withContext(Dispatchers.IO) {
        val config = try {
            configStore.load()
        } catch (_: Exception) {
            GalleryConfig()
        }
        val overrides = try {
            database.dateOverrides()
        } catch (_: Exception) {
            emptyMap()
        }
        val cached = try {
            database.loadPhotoCacheEntries()
        } catch (_: Exception) {
            null
        }
        val rotations = try {
            database.rotationOverrides()
        } catch (_: Exception) {
            emptyMap()
        }
        val favorites = try {
            database.favoritePaths()
        } catch (_: Exception) {
            emptySet()
        }
        val notes = try {
            database.allNotes()
        } catch (_: Exception) {
            emptyMap()
        }
        val collections = try {
            database.virtualAlbums()
        } catch (_: Exception) {
            emptyList()
        }
        val trash = try {
            database.trashItems()
        } catch (_: Exception) {
            emptyList()
        }
        showHiddenFolders = config.showHiddenFolders
        mainHandler.post {
            _state.update { current ->
                derive(
                    current.copy(
                        libraryPath = config.libraryPath,
                        showHiddenFolders = config.showHiddenFolders,
                        albumLayout = config.albumLayout,
                        collectionLayout = config.collectionLayout,
                        themeMode = ThemeMode.fromKey(config.themeMode),
                        accentColor = AccentColor.fromKey(config.accentColor),
                        rotationTurns = rotations,
                        favoritePaths = favorites,
                        dateOverrides = overrides,
                        notes = notes,
                        virtualAlbums = collections,
                        trashItems = trash,
                    ),
                )
            }
        }
        if (!config.hasLibrary) {
            publish(emptyList(), loading = false, configured = false, rescanning = false)
            return@withContext
        }

        val root = File(config.libraryPath!!)
        val rootPrefix = root.path.trimEnd(File.separatorChar) + File.separatorChar
        val cachedInRoot = cached.orEmpty().filter {
            it.photo.path.startsWith(rootPrefix) || it.photo.path == root.path
        }
        if (!root.isDirectory) {
            // Drive not mounted: keep the cached listing and show the banner.
            publish(
                cachedInRoot.map { applyOverride(it.photo, overrides) },
                loading = false,
                configured = true,
                rescanning = false,
                driveMissing = true,
            )
            return@withContext
        }
        val cachedIndex = cachedInRoot.associateBy { it.photo.path }
        val hadCache = cachedInRoot.isNotEmpty()
        // Show the SQLite cache at once, then rescan in the background.
        if (hadCache) {
            publish(
                cachedInRoot.map { applyOverride(it.photo, overrides) },
                loading = false,
                configured = true,
                rescanning = true,
            )
        } else {
            publish(emptyList(), loading = true, configured = true, rescanning = true)
        }
        rescanMutex.withLock {
            runRescan(root, cachedIndex, overrides, publishPartial = !hadCache)
        }
    }

    /** Checks the library folder at an interval and watches for a missing drive. */
    private fun startDriveWatcher() {
        viewModelScope.launch(Dispatchers.IO) {
            var misses = 0
            while (isActive) {
                delay(watchIntervalMs)
                val path = _state.value.libraryPath
                if (path.isNullOrEmpty()) {
                    misses = 0
                    continue
                }
                val present = try {
                    File(path).isDirectory
                } catch (_: Exception) {
                    true
                }
                if (present) {
                    misses = 0
                    if (_state.value.driveMissing) {
                        mainHandler.post { _state.update { it.copy(driveMissing = false) } }
                        rescanBlocking(path)
                    }
                } else {
                    misses++
                    if (misses >= 3 && !_state.value.driveMissing) {
                        diagnostics.log("DRIVE missing path=$path")
                        mainHandler.post { _state.update { it.copy(driveMissing = true) } }
                    }
                }
            }
        }
    }

    /** Rescan the library in the background, keeping the current photos on screen. */
    fun rescan() {
        viewModelScope.launch(Dispatchers.IO) {
            val rootPath = _state.value.libraryPath ?: return@launch
            rescanBlocking(rootPath)
        }
    }

    private suspend fun rescanBlocking(rootPath: String) {
        rescanMutex.withLock {
            mainHandler.post { _state.update { it.copy(isRescanning = true) } }
            val cachedIndex = try {
                database.loadPhotoCacheEntries().orEmpty().associateBy { it.photo.path }
            } catch (_: Exception) {
                emptyMap()
            }
            runRescan(
                File(rootPath),
                cachedIndex,
                _state.value.dateOverrides,
                publishPartial = false,
            )
        }
    }

    private fun launchIo(block: suspend () -> Unit) {
        viewModelScope.launch(Dispatchers.IO) {
            try {
                block()
            } catch (_: Exception) {
            }
        }
    }

    private suspend fun runRescan(
        root: File,
        cachedIndex: Map<String, CachedPhotoEntry>,
        overrides: Map<String, Long>,
        publishPartial: Boolean,
    ) {
        // Keep the current listing when the drive is missing or the scan fails.
        val scanned = if (root.isDirectory) {
            try {
                scanLibrary(root, showHiddenFolders)
            } catch (_: Exception) {
                null
            }
        } else {
            null
        }
        if (scanned == null) {
            diagnostics.log("SCAN skipped (library folder missing) library=${root.path}")
            mainHandler.post {
                _state.update { it.copy(isLoading = false, isRescanning = false, driveMissing = true) }
            }
            return
        }
        diagnostics.recordScanSummary(
            libraryPath = root.path,
            scannedCount = scanned.size,
            cacheCount = cachedIndex.size,
            duplicateCount = 0,
        )
        val result = ArrayList<PhotoItem>(scanned.size)
        for (item in scanned) {
            val old = cachedIndex[item.path]
            // Reuse current cache rows for unchanged files. Only new or
            // changed files are read from disk.
            val reusable = old != null && old.valid &&
                old.photo.sizeBytes == item.sizeBytes &&
                old.photo.modifiedAtMs == item.modifiedAtMs &&
                old.photo.isVideo == item.isVideo
            val merged = if (reusable) old!!.photo.copy(name = item.name, album = item.album) else enrich(item)
            result.add(applyOverride(merged, overrides))
            if (publishPartial && result.size % 100 == 0) {
                publish(ArrayList(result), loading = false, configured = true, rescanning = true)
            }
        }
        val scannedPaths = scanned.mapTo(HashSet()) { it.path }
        val trashedOriginals = try {
            database.trashItems().mapTo(HashSet()) { it.originalPath }
        } catch (_: Exception) {
            emptySet()
        }
        // Only clean metadata for files that are really gone: keep it for
        // trashed files and for hidden files when hidden folders are off.
        val missing = cachedIndex.keys.filter { path ->
            path !in scannedPaths && path !in trashedOriginals && !File(path).exists()
        }
        var collections: List<VirtualAlbum>? = null
        if (missing.isNotEmpty()) {
            try {
                database.removeMissingPaths(missing)
                collections = database.virtualAlbums()
            } catch (_: Exception) {
            }
        }
        try {
            database.savePhotoCache(result)
        } catch (_: Exception) {
        }
        if (missing.isNotEmpty()) {
            val gone = missing.toSet()
            mainHandler.post { dropPaths(gone, collections) }
        }
        publish(
            result,
            loading = false,
            configured = true,
            rescanning = false,
            folders = topLevelFolders(root),
            driveMissing = false,
        )
    }

    private fun topLevelFolders(root: File): List<String> {
        val entries = try {
            root.listFiles()
        } catch (_: Exception) {
            null
        } ?: return emptyList()
        return entries.filter { entry ->
            entry.isDirectory &&
                entry.name != Scanner.TRASH_DIR &&
                (showHiddenFolders || !entry.name.startsWith(".")) &&
                !Files.isSymbolicLink(entry.toPath())
        }.map { it.name }
    }

    private fun enrich(item: PhotoItem): PhotoItem {
        val file = File(item.path)
        val date = try {
            DateResolver.resolveDateTaken(file, item.isVideo)
                ?.atZone(ZoneId.systemDefault())?.toInstant()?.toEpochMilli()
        } catch (_: Exception) {
            null
        }
        val ratio = if (item.isVideo) {
            1.0
        } else {
            try {
                JpegInspector.readDimensions(file)
                    ?.let { it.width.toDouble() / it.height }
                    ?.takeIf { it.isFinite() && it > 0.0 }
                    ?: 1.0
            } catch (_: Exception) {
                1.0
            }
        }
        return item.copy(dateTakenMs = date, aspectRatio = ratio)
    }

    private fun applyOverride(item: PhotoItem, overrides: Map<String, Long>): PhotoItem {
        val date = overrides[item.path] ?: return item
        return item.copy(dateTakenMs = date)
    }

    fun setZoom(level: Int) {
        _state.update { current ->
            val zoom = ZoomLevels.clamp(level)
            if (zoom == current.zoomLevel) current else derive(current.copy(zoomLevel = zoom))
        }
    }

    fun setSort(mode: SortMode) {
        _state.update { current -> derive(current.copy(sortMode = mode)) }
    }

    /** Called by the grid with the photos near the viewport. */
    fun onVisiblePhotos(photos: List<PhotoItem>) {
        loader.setVisible(photos)
    }

    // ---- Tabs, search and albums ----

    fun setTab(tab: GalleryTab) {
        _state.update { current ->
            derive(
                current.copy(
                    tab = tab,
                    albumPath = null,
                    collectionId = null,
                    collectionName = null,
                    collectionPaths = emptySet(),
                    selectionMode = false,
                    selectedPaths = emptySet(),
                ),
            )
        }
    }

    fun setSearchQuery(query: String) {
        _state.update { current -> derive(current.copy(searchQuery = query)) }
    }

    fun openAlbum(path: String) {
        _state.update { current ->
            derive(
                current.copy(
                    tab = GalleryTab.ALBUMS,
                    albumPath = path,
                    collectionId = null,
                    collectionName = null,
                    collectionPaths = emptySet(),
                    selectionMode = false,
                    selectedPaths = emptySet(),
                ),
            )
        }
    }

    fun closeAlbum() {
        _state.update { current ->
            derive(current.copy(albumPath = null, selectionMode = false, selectedPaths = emptySet()))
        }
    }

    // ---- Viewer ----

    fun openViewer(photo: PhotoItem) {
        val sectionsPhotos = _state.value.sections.flatMap { it.photos }
        val photos = if (sectionsPhotos.any { it.path == photo.path }) {
            sectionsPhotos
        } else {
            PhotoSorter.sort(_state.value.photos, _state.value.sortMode)
        }
        val index = photos.indexOfFirst { it.path == photo.path }
        if (index < 0) return
        _viewer.value = ViewerUiState(photos, index)
    }

    fun closeViewer() {
        _viewer.value = null
    }

    fun onViewerPageChanged(index: Int) {
        _viewer.update { current ->
            if (current == null || current.photos.isEmpty()) {
                null
            } else {
                current.copy(index = index.coerceIn(0, current.photos.lastIndex))
            }
        }
    }

    /** Rotate the current viewer photo by quarter turns: -1 left, +1 right. */
    fun rotateCurrent(delta: Int = 1) {
        val current = _viewer.value ?: return
        val photo = current.photos.getOrNull(current.index) ?: return
        val turns = ViewerRotation.step(_state.value.rotationTurns[photo.path] ?: 0, delta)
        _state.update {
            val rotations = if (turns == 0) it.rotationTurns - photo.path else it.rotationTurns + (photo.path to turns)
            it.copy(rotationTurns = rotations, layoutVersion = it.layoutVersion + 1)
        }
        viewModelScope.launch(Dispatchers.IO) {
            try {
                database.setRotationOverride(photo.path, turns)
            } catch (_: Exception) {
            }
        }
    }

    /**
     * Set a date-taken override for the current viewer photo. Null clears the
     * override and restores the date from the file (like Flutter setDateTaken).
     */
    fun setDateTaken(ms: Long?) {
        val current = _viewer.value ?: return
        val photo = current.photos.getOrNull(current.index) ?: return
        if (ms != null) {
            _state.update { it.copy(dateOverrides = it.dateOverrides + (photo.path to ms)) }
            applyPhotoDate(photo.path, ms)
        } else {
            _state.update { it.copy(dateOverrides = it.dateOverrides - photo.path) }
        }
        viewModelScope.launch(Dispatchers.IO) {
            try {
                database.setDateOverride(photo.path, ms)
            } catch (_: Exception) {
            }
            if (ms == null) {
                val restored = try {
                    DateResolver.resolveDateTaken(File(photo.path), photo.isVideo)
                        ?.atZone(ZoneId.systemDefault())?.toInstant()?.toEpochMilli()
                } catch (_: Exception) {
                    null
                }
                mainHandler.post { applyPhotoDate(photo.path, restored) }
            }
        }
    }

    private fun applyPhotoDate(path: String, dateMs: Long?) {
        _state.update { current ->
            val photos = current.photos.map { if (it.path == path) it.copy(dateTakenMs = dateMs) else it }
            derive(current.copy(photos = photos))
        }
        _viewer.update { current ->
            current?.copy(photos = current.photos.map { if (it.path == path) it.copy(dateTakenMs = dateMs) else it })
        }
    }

    fun toggleFavorite(path: String) {
        val add = path !in _state.value.favoritePaths
        _state.update {
            val updated = if (add) it.favoritePaths + path else it.favoritePaths - path
            derive(it.copy(favoritePaths = updated))
        }
        viewModelScope.launch(Dispatchers.IO) {
            try {
                if (add) database.addFavorite(path) else database.removeFavorite(path)
            } catch (_: Exception) {
            }
        }
    }

    fun deleteCurrentFromViewer() {
        val current = _viewer.value ?: return
        val photo = current.photos.getOrNull(current.index) ?: return
        val root = _state.value.libraryPath ?: return
        launchIo {
            val entries = TrashManager(File(root), database::addTrashItems).moveToTrash(listOf(photo))
            if (entries.isEmpty()) return@launchIo
            refreshTrash()
            mainHandler.post { onPhotosTrashed(setOf(photo.path)) }
        }
    }

    private fun onPhotosTrashed(paths: Set<String>) {
        _state.update { current ->
            val photos = current.photos.filterNot { it.path in paths }
            derive(
                current.copy(
                    photos = photos,
                    layoutVersion = current.layoutVersion + 1,
                    selectionMode = false,
                    selectedPaths = emptySet(),
                ),
            )
        }
        _thumbnails.update { it - paths }
        _viewer.update { current ->
            if (current == null) return@update null
            val remaining = current.photos.filterNot { it.path in paths }
            val removedBefore = current.photos.take(current.index).count { it.path in paths }
            val nextIndex = ViewerIndex.afterDelete(current.index - removedBefore, remaining.size)
            if (nextIndex == null) null else ViewerUiState(remaining, nextIndex)
        }
    }

    // ---- Notes ----

    fun saveNotes(path: String, tags: List<String>, comment: String) {
        val cleanTags = tags.map { it.trim() }.filter { it.isNotEmpty() }.distinct()
        val cleanComment = comment.trim()
        _state.update { current ->
            val notes = if (cleanTags.isEmpty() && cleanComment.isEmpty()) {
                current.notes - path
            } else {
                current.notes + (path to PhotoNote(cleanTags, cleanComment))
            }
            derive(current.copy(notes = notes))
        }
        launchIo {
            try {
                if (cleanTags.isEmpty() && cleanComment.isEmpty()) {
                    database.removeNotes(path)
                } else {
                    database.saveNotes(path, cleanTags, cleanComment)
                }
            } catch (_: Exception) {
            }
        }
    }

    // ---- Album actions ----

    fun renameAlbum(albumPath: String, newName: String) {
        val rootPath = _state.value.libraryPath ?: return
        val clean = newName.trim()
        launchIo {
            val root = File(rootPath)
            val oldPrefix = File(root, albumPath).path.trimEnd(File.separatorChar) + File.separatorChar
            val newAlbumPath = if (albumPath.contains('/')) {
                albumPath.substringBeforeLast('/') + "/" + clean
            } else {
                clean
            }
            val newPrefix = File(root, newAlbumPath).path.trimEnd(File.separatorChar) + File.separatorChar
            val moves = _state.value.photos
                .filter { it.path.startsWith(oldPrefix) }
                .associate { it.path to newPrefix + it.path.removePrefix(oldPrefix) }
            val ok = LibraryOps(root).renameAlbum(albumPath, clean)
            if (!ok) return@launchIo
            mainHandler.post {
                _state.update { current -> if (current.albumPath == albumPath) derive(current.copy(albumPath = null)) else current }
            }
            migrateAndReload(rootPath, moves)
        }
    }

    fun dissolveAlbum(albumPath: String) {
        val rootPath = _state.value.libraryPath ?: return
        launchIo {
            val moves = LibraryOps(File(rootPath)).dissolveAlbum(albumPath).toMap()
            mainHandler.post {
                _state.update { current -> if (current.albumPath == albumPath) derive(current.copy(albumPath = null)) else current }
            }
            if (moves.isNotEmpty()) migrateAndReload(rootPath, moves)
        }
    }

    /** Copies moved file metadata to new paths, rescans, then refreshes state. */
    private suspend fun migrateAndReload(rootPath: String, moves: Map<String, String>) {
        if (moves.isNotEmpty()) {
            try {
                database.migratePaths(moves)
            } catch (_: Exception) {
            }
        }
        rescanBlocking(rootPath)
        reloadMetadata()
    }

    /** Reloads path-keyed metadata after files moved, including an open collection. */
    private suspend fun reloadMetadata() {
        val favorites = try { database.favoritePaths() } catch (_: Exception) { emptySet() }
        val notes = try { database.allNotes() } catch (_: Exception) { emptyMap() }
        val overrides = try { database.dateOverrides() } catch (_: Exception) { emptyMap() }
        val rotations = try { database.rotationOverrides() } catch (_: Exception) { emptyMap() }
        val collections = try { database.virtualAlbums() } catch (_: Exception) { emptyList() }
        val collectionId = _state.value.collectionId
        val collectionPaths = if (collectionId != null) {
            try { database.virtualAlbumItems(collectionId) } catch (_: Exception) { null }
        } else {
            null
        }
        mainHandler.post {
            _state.update { current ->
                derive(
                    current.copy(
                        favoritePaths = favorites,
                        notes = notes,
                        dateOverrides = overrides,
                        rotationTurns = rotations,
                        virtualAlbums = collections,
                        collectionPaths = collectionPaths ?: current.collectionPaths,
                    ),
                )
            }
        }
    }

    fun deleteAlbum(albumPath: String) {
        val rootPath = _state.value.libraryPath ?: return
        val photos = _state.value.photos.filter {
            it.album == albumPath || it.album.startsWith("$albumPath/")
        }
        launchIo {
            val root = File(rootPath)
            if (photos.isNotEmpty()) {
                TrashManager(root, database::addTrashItems).moveToTrash(photos)
            }
            try {
                File(root, albumPath).deleteRecursively()
            } catch (_: Exception) {
            }
            refreshTrash()
            mainHandler.post {
                val trashedPaths = photos.map { it.path }.toSet()
                _state.update { current ->
                    derive(
                        current.copy(
                            albumPath = null,
                            photos = current.photos.filterNot { it.path in trashedPaths },
                            layoutVersion = current.layoutVersion + 1,
                        ),
                    )
                }
                _thumbnails.update { map -> map - trashedPaths }
            }
            rescanBlocking(rootPath)
        }
    }

    // ---- Virtual collections ----

    private suspend fun refreshCollections() {
        val list = try {
            database.virtualAlbums()
        } catch (_: Exception) {
            return
        }
        mainHandler.post { _state.update { derive(it.copy(virtualAlbums = list)) } }
    }

    fun createCollection(name: String) {
        val clean = name.trim()
        if (clean.isEmpty()) return
        launchIo {
            try {
                database.createVirtualAlbum(clean)
            } catch (_: Exception) {
            }
            refreshCollections()
        }
    }

    fun createSelectedCollection(name: String) {
        val clean = name.trim()
        if (clean.isEmpty()) return
        val paths = _state.value.selectedPaths.toList()
        launchIo {
            try {
                val id = database.createVirtualAlbum(clean)
                if (paths.isNotEmpty()) database.addToVirtualAlbum(id, paths)
            } catch (_: Exception) {
            }
            refreshCollections()
            mainHandler.post {
                _state.update { derive(it.copy(selectionMode = false, selectedPaths = emptySet())) }
            }
        }
    }

    fun renameCollection(id: Long, name: String) {
        val clean = name.trim()
        if (clean.isEmpty()) return
        launchIo {
            try {
                database.renameVirtualAlbum(id, clean)
            } catch (_: Exception) {
            }
            refreshCollections()
            mainHandler.post {
                _state.update { current ->
                    if (current.collectionId == id) derive(current.copy(collectionName = clean)) else current
                }
            }
        }
    }

    fun deleteCollection(id: Long) {
        launchIo {
            try {
                database.deleteVirtualAlbum(id)
            } catch (_: Exception) {
            }
            refreshCollections()
            mainHandler.post {
                _state.update { current ->
                    if (current.collectionId == id) {
                        derive(
                            current.copy(
                                collectionId = null,
                                collectionName = null,
                                collectionPaths = emptySet(),
                                selectionMode = false,
                                selectedPaths = emptySet(),
                            ),
                        )
                    } else {
                        current
                    }
                }
            }
        }
    }

    fun openCollection(id: Long, name: String) {
        launchIo {
            val paths = try {
                database.virtualAlbumItems(id)
            } catch (_: Exception) {
                emptySet()
            }
            mainHandler.post {
                _state.update { current ->
                    derive(
                        current.copy(
                            tab = GalleryTab.ALBUMS,
                            albumPath = null,
                            collectionId = id,
                            collectionName = name,
                            collectionPaths = paths,
                            selectionMode = false,
                            selectedPaths = emptySet(),
                        ),
                    )
                }
            }
        }
    }

    fun closeCollection() {
        _state.update { current ->
            derive(
                current.copy(
                    collectionId = null,
                    collectionName = null,
                    collectionPaths = emptySet(),
                    selectionMode = false,
                    selectedPaths = emptySet(),
                ),
            )
        }
    }

    fun addToCollection(id: Long, paths: List<String>) {
        if (paths.isEmpty()) return
        launchIo {
            try {
                database.addToVirtualAlbum(id, paths)
            } catch (_: Exception) {
            }
            refreshCollections()
            val added = paths.toSet()
            mainHandler.post {
                _state.update { current ->
                    val inCollection = if (current.collectionId == id) current.collectionPaths + added else current.collectionPaths
                    derive(current.copy(collectionPaths = inCollection, selectionMode = false, selectedPaths = emptySet()))
                }
            }
        }
    }

    fun removeFromCollection(id: Long, paths: List<String>) {
        if (paths.isEmpty()) return
        launchIo {
            try {
                database.removeFromVirtualAlbum(id, paths)
            } catch (_: Exception) {
            }
            refreshCollections()
            val removed = paths.toSet()
            mainHandler.post {
                _state.update { current ->
                    val inCollection = if (current.collectionId == id) current.collectionPaths - removed else current.collectionPaths
                    derive(current.copy(collectionPaths = inCollection, selectionMode = false, selectedPaths = emptySet()))
                }
            }
        }
    }

    fun addSelectedToCollection(id: Long) {
        addToCollection(id, _state.value.selectedPaths.toList())
    }

    fun removeSelectedFromCollection() {
        val id = _state.value.collectionId ?: return
        removeFromCollection(id, _state.value.selectedPaths.toList())
    }

    // ---- Bulk selection ----

    fun enterSelection(path: String) {
        _state.update { it.copy(selectionMode = true, selectedPaths = it.selectedPaths + path) }
    }

    fun toggleSelectionMode() {
        _state.update { current ->
            if (current.selectionMode) {
                current.copy(selectionMode = false, selectedPaths = emptySet())
            } else {
                current.copy(selectionMode = true, selectedPaths = emptySet())
            }
        }
    }

    fun toggleSelected(path: String) {
        _state.update { current ->
            val next = if (path in current.selectedPaths) current.selectedPaths - path else current.selectedPaths + path
            current.copy(selectedPaths = next)
        }
    }

    fun clearSelection() {
        _state.update { it.copy(selectionMode = false, selectedPaths = emptySet()) }
    }

    /** Selects every photo in the current grid sections. */
    fun selectAll() {
        val paths = _state.value.sections
            .flatMap { section -> section.photos.map { it.path } }
            .toSet()
        _state.update { it.copy(selectionMode = true, selectedPaths = paths) }
    }

    /** Clears selected paths but keeps selection mode open. */
    fun deselectAll() {
        _state.update { it.copy(selectedPaths = emptySet()) }
    }

    fun setFavoritesSelected(favorite: Boolean) {
        val paths = _state.value.selectedPaths
        if (paths.isEmpty()) return
        _state.update { current ->
            val updated = if (favorite) current.favoritePaths + paths else current.favoritePaths - paths
            derive(current.copy(favoritePaths = updated))
        }
        launchIo {
            for (path in paths) {
                try {
                    if (favorite) database.addFavorite(path) else database.removeFavorite(path)
                } catch (_: Exception) {
                }
            }
        }
    }

    fun moveSelectedToAlbum(albumPath: String) {
        val rootPath = _state.value.libraryPath ?: return
        val photos = _state.value.photos.filter { it.path in _state.value.selectedPaths }
        if (photos.isEmpty()) return
        launchIo {
            val moves = LibraryOps(File(rootPath)).movePhotosToAlbum(photos, albumPath).toMap()
            mainHandler.post {
                _state.update { derive(it.copy(selectionMode = false, selectedPaths = emptySet())) }
            }
            migrateAndReload(rootPath, moves)
        }
    }

    fun deleteSelectedToTrash() {
        val rootPath = _state.value.libraryPath ?: return
        val photos = _state.value.photos.filter { it.path in _state.value.selectedPaths }
        if (photos.isEmpty()) return
        launchIo {
            TrashManager(File(rootPath), database::addTrashItems).moveToTrash(photos)
            refreshTrash()
            mainHandler.post { onPhotosTrashed(photos.map { it.path }.toSet()) }
        }
    }

    // ---- Trash ----

    private suspend fun refreshTrash() {
        val items = try {
            database.trashItems()
        } catch (_: Exception) {
            return
        }
        mainHandler.post { _state.update { it.copy(trashItems = items) } }
    }

    fun restoreTrashItem(item: TrashEntry) {
        val rootPath = _state.value.libraryPath ?: return
        launchIo {
            val target = LibraryOps(File(rootPath)).restoreTrashItem(item) ?: return@launchIo
            try {
                database.removeTrashItems(listOf(item.trashedPath))
            } catch (_: Exception) {
            }
            refreshTrash()
            if (target.path != item.originalPath) {
                migrateAndReload(rootPath, mapOf(item.originalPath to target.path))
            } else {
                rescanBlocking(rootPath)
            }
        }
    }

    fun emptyTrash() {
        val rootPath = _state.value.libraryPath ?: return
        val items = _state.value.trashItems
        launchIo {
            val trashed = mutableListOf<String>()
            val originals = mutableListOf<String>()
            for (item in items) {
                try {
                    File(item.trashedPath).delete()
                } catch (_: Exception) {
                }
                trashed.add(item.trashedPath)
                originals.add(item.originalPath)
            }
            try {
                if (trashed.isNotEmpty()) database.removeTrashItems(trashed)
                if (originals.isNotEmpty()) database.removeMissingPaths(originals)
            } catch (_: Exception) {
            }
            try {
                File(rootPath, Scanner.TRASH_DIR).deleteRecursively()
            } catch (_: Exception) {
            }
            val collections = try {
                database.virtualAlbums()
            } catch (_: Exception) {
                null
            }
            refreshTrash()
            val gone = originals.toSet()
            mainHandler.post { dropPaths(gone, collections) }
        }
    }

    /** Removes metadata for paths that are gone from disk. Call on the main thread. */
    private fun dropPaths(gone: Set<String>, collections: List<VirtualAlbum>? = null) {
        if (gone.isEmpty()) return
        _state.update { current ->
            derive(
                current.copy(
                    favoritePaths = current.favoritePaths - gone,
                    notes = current.notes - gone,
                    dateOverrides = current.dateOverrides - gone,
                    collectionPaths = current.collectionPaths - gone,
                    virtualAlbums = collections ?: current.virtualAlbums,
                ),
            )
        }
    }

    private fun updatePhotoAspect(path: String, ratio: Double) {
        _state.update { current ->
            var changed = false
            val updated = current.photos.map { photo ->
                if (photo.path == path && photo.aspectRatio == 1.0) {
                    changed = true
                    photo.copy(aspectRatio = ratio)
                } else {
                    photo
                }
            }
            if (!changed) {
                current
            } else {
                derive(current.copy(photos = updated, layoutVersion = current.layoutVersion + 1))
            }
        }
    }

    private fun publish(
        photos: List<PhotoItem>,
        loading: Boolean,
        configured: Boolean,
        rescanning: Boolean,
        folders: List<String>? = null,
        driveMissing: Boolean? = null,
    ) {
        mainHandler.post {
            _state.update { current ->
                derive(
                    current.copy(
                        isLoading = loading,
                        isRescanning = rescanning,
                        configured = configured,
                        photos = photos,
                        topLevelFolders = folders ?: current.topLevelFolders,
                        driveMissing = driveMissing ?: current.driveMissing,
                    ),
                )
            }
        }
    }

    private fun derive(state: GalleryUiState): GalleryUiState {
        val albums = AlbumBuilder.build(state.photos, state.topLevelFolders)
        val sections = when (state.tab) {
            GalleryTab.ALBUMS -> {
                val albumPath = state.albumPath
                when {
                    state.collectionId != null -> {
                        val items = state.photos.filter { it.path in state.collectionPaths }
                        if (items.isEmpty()) emptyList() else sectionsFor(items, state.sortMode, state.zoomLevel)
                    }
                    albumPath != null -> {
                        val inAlbum = state.photos.filter { it.album == albumPath }
                        if (inAlbum.isEmpty()) emptyList() else sectionsFor(inAlbum, state.sortMode, state.zoomLevel)
                    }
                    else -> emptyList()
                }
            }
            GalleryTab.FAVORITES -> {
                val favorites = state.photos.filter { it.path in state.favoritePaths }
                if (favorites.isEmpty()) {
                    emptyList()
                } else {
                    listOf(DateSection("Favorites", PhotoSorter.sort(favorites, state.sortMode)))
                }
            }
            GalleryTab.PHOTOS -> {
                val visible = LibrarySearch.filter(state.photos, state.notes, state.searchQuery)
                sectionsFor(visible, state.sortMode, state.zoomLevel)
            }
            GalleryTab.TRASH -> emptyList()
        }
        return state.copy(albums = albums, sections = sections)
    }

    private fun sectionsFor(photos: List<PhotoItem>, mode: SortMode, zoom: Int): List<DateSection> =
        DateGrouper.buildSections(PhotoSorter.sort(photos, mode), mode, zoom)

    // ---- Settings, import, export, report ----

    fun setShowHiddenFolders(enabled: Boolean) {
        launchIo {
            try {
                configStore.saveShowHiddenFolders(enabled)
            } catch (_: Exception) {
            }
            showHiddenFolders = enabled
            mainHandler.post {
                _state.update {
                    it.copy(
                        showHiddenFolders = enabled,
                        notice = if (enabled) "Hidden folders shown" else "Hidden folders hidden",
                    )
                }
            }
            val rootPath = _state.value.libraryPath ?: return@launchIo
            rescanBlocking(rootPath)
        }
    }

    fun setThemeMode(mode: ThemeMode) {
        mainHandler.post { _state.update { it.copy(themeMode = mode) } }
        launchIo {
            try {
                configStore.saveThemeMode(mode.key)
            } catch (_: Exception) {
            }
        }
    }

    fun setAccentColor(accent: AccentColor) {
        mainHandler.post { _state.update { it.copy(accentColor = accent) } }
        launchIo {
            try {
                configStore.saveAccentColor(accent.key)
            } catch (_: Exception) {
            }
        }
    }

    fun setAlbumLayout(layout: String) {
        val clean = if (layout == "list") "list" else "grid"
        mainHandler.post { _state.update { it.copy(albumLayout = clean) } }
        launchIo {
            try {
                configStore.saveAlbumLayout(clean)
            } catch (_: Exception) {
            }
        }
    }

    fun setCollectionLayout(layout: String) {
        val clean = if (layout == "list") "list" else "grid"
        mainHandler.post { _state.update { it.copy(collectionLayout = clean) } }
        launchIo {
            try {
                configStore.saveCollectionLayout(clean)
            } catch (_: Exception) {
            }
        }
    }

    /** Saves a new library path and rescans. Returns false for a missing folder. */
    fun setLibraryPath(path: String): Boolean {
        val clean = path.trim()
        if (clean.isEmpty() || !File(clean).isDirectory) return false
        launchIo {
            try {
                configStore.saveLibraryPath(clean)
            } catch (_: Exception) {
            }
            mainHandler.post {
                _state.update { current ->
                    derive(
                        current.copy(
                            libraryPath = clean,
                            configured = true,
                            driveMissing = false,
                            photos = emptyList(),
                            topLevelFolders = emptyList(),
                            albumPath = null,
                            collectionId = null,
                            collectionName = null,
                            collectionPaths = emptySet(),
                            selectionMode = false,
                            selectedPaths = emptySet(),
                            notice = "Library updated",
                        ),
                    )
                }
            }
            rescanBlocking(clean)
        }
        return true
    }

    fun rebuildThumbnails(onDone: (Int) -> Unit = {}) {
        launchIo {
            var removed = 0
            val dir = File(getApplication<Application>().filesDir, AppFiles.THUMBNAILS_DIR)
            try {
                dir.listFiles()?.forEach { file ->
                    if (file.isFile && file.delete()) removed++
                }
            } catch (_: Exception) {
            }
            val old = loader
            loader = newLoader()
            old.close()
            mainHandler.post {
                _thumbnails.value = emptyMap()
                _state.update {
                    it.copy(
                        notice = "Cleared $removed cached preview(s)",
                        thumbnailVersion = it.thumbnailVersion + 1,
                    )
                }
                onDone(removed)
            }
        }
    }

    fun importFiles(files: List<File>, subFolder: String?, onDone: (Int) -> Unit = {}) {
        val rootPath = _state.value.libraryPath ?: return
        launchIo {
            val transfer = PhotoTransfer(File(rootPath))
            var count = 0
            for (file in files) {
                if (!MediaTypes.isSupported(file.name)) continue
                if (transfer.importFile(file, subFolder) != null) count++
            }
            if (count > 0) rescanBlocking(rootPath)
            mainHandler.post {
                _state.update { it.copy(notice = "Imported $count file(s)") }
                onDone(count)
            }
        }
    }

    fun importUris(
        resolver: ContentResolver,
        uris: List<Uri>,
        subFolder: String?,
        onDone: (Int) -> Unit = {},
    ) {
        val rootPath = _state.value.libraryPath ?: return
        launchIo {
            val tempDir = File(getApplication<Application>().cacheDir, "import")
            val files = uris.mapNotNull { uri -> AndroidImporter.copyToTemp(resolver, uri, tempDir) }
            try {
                val transfer = PhotoTransfer(File(rootPath))
                var count = 0
                for (file in files) {
                    if (!MediaTypes.isSupported(file.name)) continue
                    if (transfer.importFile(file, subFolder) != null) count++
                }
                if (count > 0) rescanBlocking(rootPath)
                mainHandler.post {
                    _state.update { it.copy(notice = "Imported $count file(s)") }
                    onDone(count)
                }
            } finally {
                files.forEach { it.delete() }
            }
        }
    }

    fun exportPhotos(paths: List<String>, onDone: (Int) -> Unit = {}) {
        if (paths.isEmpty()) return
        val dir = downloadDir
        launchIo {
            val transfer = PhotoTransfer(dir)
            var count = 0
            for (path in paths) {
                if (transfer.exportFile(File(path), dir) != null) count++
            }
            mainHandler.post {
                _state.update { it.copy(notice = "Downloaded $count file(s) to Downloads") }
                onDone(count)
            }
        }
    }

    fun exportBackupReport(onDone: (BackupReportState?) -> Unit = {}) {
        val photos = _state.value.photos
        launchIo {
            val target = try {
                BackupReport.write(photos, File(downloadDir, "portagallery_report.csv"))
            } catch (_: Exception) {
                null
            }
            val result = if (target != null) {
                BackupReportState(target.path, BackupReport.summary(photos))
            } else {
                null
            }
            mainHandler.post {
                _state.update {
                    it.copy(
                        backupReport = result,
                        notice = if (result != null) "Backup report saved" else "Could not save report",
                    )
                }
                onDone(result)
            }
        }
    }

    fun clearBackupReport() {
        _state.update { it.copy(backupReport = null) }
    }

    fun copyLogToDownloads(onDone: (File?) -> Unit = {}) {
        val source = diagnostics.logPath?.let { File(it) }
        val dir = downloadDir
        launchIo {
            val copied = try {
                if (source != null && source.isFile) PhotoTransfer(dir).exportFile(source, dir) else null
            } catch (_: Exception) {
                null
            }
            mainHandler.post {
                _state.update {
                    it.copy(notice = if (copied != null) "Copied log to ${copied.path}" else "No log file yet")
                }
                onDone(copied)
            }
        }
    }

    fun clearNotice() {
        _state.update { it.copy(notice = null) }
    }

    // ---- Duplicates ----

    fun scanDuplicates() {
        launchIo {
            val photos = _state.value.photos
            mainHandler.post {
                _state.update {
                    it.copy(
                        duplicatesScanning = true,
                        duplicateGroups = emptyList(),
                        duplicateSelected = emptySet(),
                        duplicatesScanned = 0,
                        duplicatesTotal = 0,
                    )
                }
            }
            val groups = DuplicateFinder.findDuplicates(
                photos,
                onProgress = { scanned, total ->
                    if (scanned == total || scanned <= 1 || total <= 20 ||
                        scanned % maxOf(1, total / 20) == 0
                    ) {
                        mainHandler.post {
                            _state.update { it.copy(duplicatesScanned = scanned, duplicatesTotal = total) }
                        }
                    }
                },
                lookup = { photo ->
                    synchronized(cacheLock) {
                        signatureCache[photo.path]
                            ?.takeIf {
                                it.sizeBytes == photo.sizeBytes && it.modifiedAtMs == photo.modifiedAtMs
                            }
                            ?.signature
                    }
                },
                store = { photo, signature ->
                    synchronized(cacheLock) {
                        signatureCache[photo.path] = SignatureCacheEntry(
                            photo.sizeBytes,
                            photo.modifiedAtMs,
                            signature,
                        )
                    }
                },
            )
            val preselect = groups.flatMap { it.drop(1) }.mapTo(HashSet()) { it.path }
            mainHandler.post {
                _state.update {
                    it.copy(
                        duplicateGroups = groups,
                        duplicatesScanning = false,
                        duplicateSelected = preselect,
                    )
                }
            }
        }
    }

    fun toggleDuplicateSelected(path: String) {
        _state.update { current ->
            val next = if (path in current.duplicateSelected) {
                current.duplicateSelected - path
            } else {
                current.duplicateSelected + path
            }
            current.copy(duplicateSelected = next)
        }
    }

    fun trashSelectedDuplicates() {
        val rootPath = _state.value.libraryPath ?: return
        val selected = _state.value.duplicateSelected
        if (selected.isEmpty()) return
        val photos = _state.value.duplicateGroups.flatten()
            .filter { it.path in selected }
            .distinctBy { it.path }
        if (photos.isEmpty()) return
        launchIo {
            val count = TrashManager(File(rootPath), database::addTrashItems).moveToTrash(photos).size
            refreshTrash()
            mainHandler.post {
                onPhotosTrashed(selected)
                _state.update { current ->
                    val remaining = current.duplicateGroups
                        .map { group -> group.filterNot { it.path in selected } }
                        .filter { it.size > 1 }
                    current.copy(
                        duplicateGroups = remaining,
                        duplicateSelected = emptySet(),
                        notice = "Moved $count item(s) to trash",
                    )
                }
            }
        }
    }

    // ---- Map ----

    fun loadMapPoints() {
        val photos = _state.value.photos.filter { !it.isVideo && GpsReader.isCandidate(it.path) }
        val token = ++mapScanToken
        mapJob?.cancel()
        _state.update {
            it.copy(
                mapScanning = true,
                mapPoints = emptyList(),
                mapScanned = 0,
                mapTotal = photos.size,
            )
        }
        mapJob = viewModelScope.launch(Dispatchers.IO) {
            val diskRows = try {
                nativeCache.load("gps")
            } catch (_: Exception) {
                emptyMap()
            }
            val points = ArrayList<MapPhoto>()
            val missing = ArrayList<PhotoItem>()
            for (photo in photos) {
                val memory = synchronized(cacheLock) { gpsCache[photo.path] }
                var geo: GeoPoint? = null
                var known = false
                if (memory != null && memory.sizeBytes == photo.sizeBytes &&
                    memory.modifiedAtMs == photo.modifiedAtMs) {
                    geo = memory.point
                    known = true
                } else {
                    val row = diskRows[photo.path]
                    if (row != null && row.sizeBytes == photo.sizeBytes &&
                        row.modifiedAtMs == photo.modifiedAtMs) {
                        geo = GpsReader.decode(row.value)
                        known = true
                        synchronized(cacheLock) {
                            gpsCache[photo.path] = GpsCacheEntry(photo.sizeBytes, photo.modifiedAtMs, geo)
                        }
                    }
                }
                if (!known) {
                    missing.add(photo)
                } else if (geo != null) {
                    points.add(MapPhoto(photo, geo.lat, geo.lon))
                }
            }
            val total = photos.size
            val initialScanned = total - missing.size
            mainHandler.post {
                if (token != mapScanToken) return@post
                _state.update {
                    it.copy(
                        mapPoints = ArrayList(points),
                        mapScanned = initialScanned,
                        mapTotal = total,
                        mapScanning = missing.isNotEmpty(),
                    )
                }
            }
            if (missing.isEmpty()) return@launch

            // Read folders in path order so disk seeks stay low on slow storage.
            val ordered = missing.sortedBy { it.path }
            val pendingRows = ArrayList<Pair<String, NativeCacheEntry>>()
            var scanned = initialScanned
            var lastPublish = System.nanoTime()
            for ((index, photo) in ordered.withIndex()) {
                if (!isActive || token != mapScanToken) break
                val geo = GpsReader.read(File(photo.path))
                if (!isActive || token != mapScanToken) break
                synchronized(cacheLock) {
                    gpsCache[photo.path] = GpsCacheEntry(photo.sizeBytes, photo.modifiedAtMs, geo)
                }
                pendingRows.add(
                    photo.path to NativeCacheEntry(
                        photo.sizeBytes,
                        photo.modifiedAtMs,
                        GpsReader.encode(geo),
                    ),
                )
                if (geo != null) points.add(MapPhoto(photo, geo.lat, geo.lon))
                scanned++
                val done = index == ordered.lastIndex
                val now = System.nanoTime()
                if (!isActive || token != mapScanToken) break
                if (done || ordered.size <= 32 || pendingRows.size >= 256 ||
                    (index + 1) % 64 == 0 || now - lastPublish >= 150_000_000L) {
                    if (pendingRows.isNotEmpty()) {
                        val rows = ArrayList(pendingRows)
                        pendingRows.clear()
                        try {
                            nativeCache.putMany("gps", rows)
                        } catch (_: Exception) {
                        }
                    }
                    val snapshot = ArrayList(points)
                    val scannedNow = scanned
                    val doneNow = done
                    mainHandler.post {
                        if (token != mapScanToken) return@post
                        _state.update {
                            it.copy(
                                mapPoints = snapshot,
                                mapScanned = scannedNow,
                                mapTotal = total,
                                mapScanning = if (doneNow) false else it.mapScanning,
                            )
                        }
                    }
                    lastPublish = now
                }
            }
        }
    }

    override fun onCleared() {
        ++mapScanToken
        mapJob?.cancel()
        nativeCache.close()
        loader.close()
        database.close()
        super.onCleared()
    }
}
