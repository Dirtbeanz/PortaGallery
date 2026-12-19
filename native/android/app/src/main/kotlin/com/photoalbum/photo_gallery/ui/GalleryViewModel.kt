package com.photoalbum.photo_gallery.ui

import android.app.Application
import android.os.Handler
import android.os.Looper
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.photoalbum.photo_gallery.AppFiles
import com.photoalbum.photo_gallery.data.ConfigStore
import com.photoalbum.photo_gallery.data.GalleryConfig
import com.photoalbum.photo_gallery.data.db.GalleryDatabase
import com.photoalbum.photo_gallery.data.metadata.DateResolver
import com.photoalbum.photo_gallery.data.metadata.JpegInspector
import com.photoalbum.photo_gallery.data.model.PhotoItem
import com.photoalbum.photo_gallery.data.scan.Scanner
import com.photoalbum.photo_gallery.data.thumb.ThumbnailCache
import com.photoalbum.photo_gallery.data.trash.TrashManager
import com.photoalbum.photo_gallery.platform.AndroidThumbnailGenerator
import com.photoalbum.photo_gallery.ui.grid.DateGrouper
import com.photoalbum.photo_gallery.ui.grid.DateSection
import com.photoalbum.photo_gallery.ui.grid.PhotoSorter
import com.photoalbum.photo_gallery.ui.grid.SortMode
import com.photoalbum.photo_gallery.ui.grid.ThumbnailLoader
import com.photoalbum.photo_gallery.ui.grid.ZoomLevels
import com.photoalbum.photo_gallery.ui.viewer.ViewerIndex
import com.photoalbum.photo_gallery.ui.viewer.ViewerRotation
import java.io.File
import java.time.ZoneId
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

data class GalleryUiState(
    val isLoading: Boolean = true,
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
)

/** Open viewer: the photo list in grid order plus the current index. */
data class ViewerUiState(val photos: List<PhotoItem>, val index: Int)

/** Grid screen state: library scan, groups, sort, zoom, and thumbnails. */
class GalleryViewModel(app: Application) : AndroidViewModel(app) {
    private val mainHandler = Handler(Looper.getMainLooper())
    private val configStore = ConfigStore(File(app.filesDir, AppFiles.CONFIG_FILE))
    private val database = GalleryDatabase(File(app.filesDir, AppFiles.DATABASE_FILE))
    private val thumbnailCache = ThumbnailCache(
        File(app.filesDir, AppFiles.THUMBNAILS_DIR),
        AndroidThumbnailGenerator(),
    )
    private val loader = ThumbnailLoader(maxWorkers = ThumbnailCache.MAX_CONCURRENT) { photo ->
        val trusted = photo.aspectRatio.takeIf { it > 0.0 && it != 1.0 }
        thumbnailCache.get(photo, trustedRatio = trusted)
    }

    private val _state = MutableStateFlow(GalleryUiState())
    val state: StateFlow<GalleryUiState> = _state.asStateFlow()

    private val _thumbnails = MutableStateFlow<Map<String, File>>(emptyMap())
    val thumbnails: StateFlow<Map<String, File>> = _thumbnails.asStateFlow()

    private val _viewer = MutableStateFlow<ViewerUiState?>(null)
    val viewer: StateFlow<ViewerUiState?> = _viewer.asStateFlow()

    init {
        loader.onReady = { photo, file ->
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
        loader.onFailed = { _ -> }
        viewModelScope.launch(Dispatchers.IO) { loadLibrary() }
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
            database.loadPhotoCache()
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
        mainHandler.post {
            _state.update {
                it.copy(
                    libraryPath = config.libraryPath,
                    rotationTurns = rotations,
                    favoritePaths = favorites,
                    dateOverrides = overrides,
                )
            }
        }
        if (!config.isConfigured) {
            publish(emptyList(), loading = false, configured = false)
            return@withContext
        }

        val root = File(config.libraryPath!!)
        val rootPrefix = root.path.trimEnd(File.separatorChar) + File.separatorChar
        val cachedInRoot = cached.orEmpty().filter {
            it.path.startsWith(rootPrefix) || it.path == root.path
        }
        val cachedIndex = cachedInRoot.associateBy { it.path }
        val hadCache = cachedInRoot.isNotEmpty()
        if (hadCache) {
            publish(cachedInRoot.map { applyOverride(it, overrides) }, loading = false, configured = true)
        }

        val scanned = Scanner(config.showHiddenFolders).scan(root)
        val result = ArrayList<PhotoItem>(scanned.size)
        for (item in scanned) {
            val old = cachedIndex[item.path]
            val enriched = if (
                old != null &&
                old.sizeBytes == item.sizeBytes &&
                old.modifiedAtMs == item.modifiedAtMs
            ) {
                old.copy(name = item.name, album = item.album)
            } else {
                enrich(item)
            }
            result.add(applyOverride(enriched, overrides))
            if (!hadCache && result.size % 100 == 0) {
                publish(ArrayList(result), loading = false, configured = true)
            }
        }
        try {
            database.savePhotoCache(result)
        } catch (_: Exception) {
        }
        publish(result, loading = false, configured = true)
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
            if (zoom == current.zoomLevel) {
                current
            } else {
                current.copy(zoomLevel = zoom, sections = sectionsFor(current.photos, current.sortMode, zoom))
            }
        }
    }

    fun setSort(mode: SortMode) {
        _state.update { current ->
            current.copy(sortMode = mode, sections = sectionsFor(current.photos, mode, current.zoomLevel))
        }
    }

    /** Called by the grid with the photos near the viewport. */
    fun onVisiblePhotos(photos: List<PhotoItem>) {
        loader.setVisible(photos)
    }

    // ---- Viewer ----

    fun openViewer(photo: PhotoItem) {
        val photos = _state.value.sections.flatMap { it.photos }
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
            current.copy(photos = photos, sections = sectionsFor(photos, current.sortMode, current.zoomLevel))
        }
        _viewer.update { current ->
            current?.copy(photos = current.photos.map { if (it.path == path) it.copy(dateTakenMs = dateMs) else it })
        }
    }

    fun toggleFavorite(path: String) {
        val add = path !in _state.value.favoritePaths
        _state.update {
            val updated = if (add) it.favoritePaths + path else it.favoritePaths - path
            it.copy(favoritePaths = updated)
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
        viewModelScope.launch(Dispatchers.IO) {
            val entries = try {
                TrashManager(File(root), database::addTrashItems).moveToTrash(listOf(photo))
            } catch (_: Exception) {
                emptyList()
            }
            if (entries.isEmpty()) return@launch
            mainHandler.post { onPhotoTrashed(photo.path) }
        }
    }

    private fun onPhotoTrashed(path: String) {
        _state.update { current ->
            val photos = current.photos.filterNot { it.path == path }
            current.copy(
                photos = photos,
                sections = sectionsFor(photos, current.sortMode, current.zoomLevel),
                layoutVersion = current.layoutVersion + 1,
            )
        }
        _thumbnails.update { it - path }
        _viewer.update { current ->
            if (current == null) return@update null
            val remaining = current.photos.filterNot { it.path == path }
            val nextIndex = ViewerIndex.afterDelete(current.index, remaining.size)
            if (nextIndex == null) null else ViewerUiState(remaining, nextIndex)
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
                current.copy(
                    photos = updated,
                    sections = sectionsFor(updated, current.sortMode, current.zoomLevel),
                    layoutVersion = current.layoutVersion + 1,
                )
            }
        }
    }

    private fun publish(photos: List<PhotoItem>, loading: Boolean, configured: Boolean) {
        mainHandler.post {
            _state.update { current ->
                current.copy(
                    isLoading = loading,
                    configured = configured,
                    photos = photos,
                    sections = sectionsFor(photos, current.sortMode, current.zoomLevel),
                )
            }
        }
    }

    private fun sectionsFor(photos: List<PhotoItem>, mode: SortMode, zoom: Int): List<DateSection> =
        DateGrouper.buildSections(PhotoSorter.sort(photos, mode), mode, zoom)

    override fun onCleared() {
        loader.close()
        database.close()
        super.onCleared()
    }
}
