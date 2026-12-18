package com.photoalbum.photo_gallery.ui

import android.app.Application
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.photoalbum.photo_gallery.data.AppConfig
import com.photoalbum.photo_gallery.data.ConfigStore
import com.photoalbum.photo_gallery.data.GalleryDatabase
import com.photoalbum.photo_gallery.data.Photo
import com.photoalbum.photo_gallery.data.PhotoNotes
import com.photoalbum.photo_gallery.data.PhotoScanner
import com.photoalbum.photo_gallery.data.ThumbnailStore
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

data class GalleryUiState(
    val configured: Boolean = false,
    val libraryPath: String? = null,
    val showHiddenFolders: Boolean = false,
    val photos: List<Photo> = emptyList(),
    val isScanning: Boolean = false,
    val error: String? = null,
)

class GalleryViewModel(application: Application) : AndroidViewModel(application) {
    private data class Metadata(
        val favorites: Set<String> = emptySet(),
        val notes: Map<String, PhotoNotes> = emptyMap(),
        val dates: Map<String, Long> = emptyMap(),
        val rotations: Map<String, Int> = emptyMap(),
    )

    private data class StartupData(
        val config: AppConfig,
        val metadata: Metadata,
    )

    private val configStore = ConfigStore(application)
    private val database = GalleryDatabase(application)
    private val thumbnails = ThumbnailStore(application)

    private var favorites: Set<String> = emptySet()
    private var notes: Map<String, PhotoNotes> = emptyMap()
    private var dateOverrides: Map<String, Long> = emptyMap()
    private var rotationOverrides: Map<String, Int> = emptyMap()

    private val _state = MutableStateFlow(GalleryUiState())
    val state: StateFlow<GalleryUiState> = _state.asStateFlow()

    private var scanJob: Job? = null

    init {
        loadLibrary()
    }

    private fun loadMetadataBlocking(): Metadata {
        return try {
            Metadata(
                favorites = database.loadFavorites(),
                notes = database.loadNotes(),
                dates = database.loadDateOverrides(),
                rotations = database.loadRotationOverrides(),
            )
        } catch (_: Throwable) {
            Metadata()
        }
    }

    private fun normalizeRotation(turns: Int): Int = ((turns % 4) + 4) % 4

    private fun applyMetadata(photos: List<Photo>): List<Photo> {
        return photos.map { photo ->
            val note = notes[photo.path]
            val overrideDate = dateOverrides[photo.path]
            photo.copy(
                dateTaken = overrideDate ?: photo.exifDateTaken,
                isFavorite = favorites.contains(photo.path),
                tags = note?.tags ?: emptyList(),
                comment = note?.comment ?: "",
                rotation = normalizeRotation(rotationOverrides[photo.path] ?: 0),
                hasDateOverride = overrideDate != null,
            )
        }
    }

    private fun refreshPhotos() {
        _state.update { current ->
            current.copy(photos = applyMetadata(current.photos))
        }
    }

    private fun reportError(prefix: String, error: Exception) {
        _state.update {
            it.copy(error = "$prefix: ${error.message ?: "unknown error"}")
        }
    }

    private fun loadLibrary() {
        viewModelScope.launch {
            val startup = withContext(Dispatchers.IO) {
                StartupData(
                    config = configStore.load(),
                    metadata = loadMetadataBlocking(),
                )
            }
            favorites = startup.metadata.favorites
            notes = startup.metadata.notes
            dateOverrides = startup.metadata.dates
            rotationOverrides = startup.metadata.rotations
            val config = startup.config
            val path = config.libraryPath
            if (path.isNullOrBlank()) {
                _state.value = GalleryUiState(
                    configured = false,
                    showHiddenFolders = config.showHiddenFolders,
                )
                return@launch
            }

            val cached = withContext(Dispatchers.IO) {
                try {
                    database.loadPhotoCache(path)
                } catch (_: Throwable) {
                    emptyList()
                }
            }
            val exists = withContext(Dispatchers.IO) { File(path).isDirectory }
            _state.update {
                it.copy(
                    configured = true,
                    libraryPath = path,
                    showHiddenFolders = config.showHiddenFolders,
                    photos = applyMetadata(cached),
                    error = if (exists) null else {
                        "Library folder is not available. Reconnect the drive or choose another folder."
                    },
                )
            }
            if (exists) {
                rescan(path, config.showHiddenFolders)
            }
        }
    }

    fun chooseLibrary(path: String) {
        val normalized = File(path.trim()).absolutePath
        if (!File(normalized).isDirectory) {
            _state.update {
                it.copy(error = "Folder does not exist: $normalized")
            }
            return
        }
        val showHidden = _state.value.showHiddenFolders
        viewModelScope.launch {
            try {
                withContext(Dispatchers.IO) {
                    configStore.save(AppConfig(normalized, showHidden))
                }
            } catch (e: Exception) {
                _state.update {
                    it.copy(error = e.message ?: "Could not save settings")
                }
                return@launch
            }
            _state.update {
                it.copy(
                    configured = true,
                    libraryPath = normalized,
                    error = null,
                )
            }
            rescan(normalized, showHidden)
        }
    }

    fun rescan(
        path: String? = _state.value.libraryPath,
        showHidden: Boolean = _state.value.showHiddenFolders,
    ) {
        if (path.isNullOrBlank()) return
        scanJob?.cancel()
        scanJob = viewModelScope.launch {
            if (!withContext(Dispatchers.IO) { File(path).isDirectory }) {
                _state.update {
                    it.copy(
                        isScanning = false,
                        error = "Library folder is not available: $path",
                    )
                }
                return@launch
            }
            _state.update { it.copy(isScanning = true, error = null) }
            try {
                val photos = PhotoScanner.scan(path, showHidden)
                if (!isActive) return@launch
                withContext(Dispatchers.IO) {
                    database.replacePhotoCache(photos)
                }
                val merged = applyMetadata(photos)
                _state.update {
                    it.copy(
                        configured = true,
                        libraryPath = path,
                        photos = merged,
                        isScanning = false,
                        error = null,
                    )
                }
            } catch (cancel: CancellationException) {
                throw cancel
            } catch (e: Exception) {
                _state.update {
                    it.copy(
                        isScanning = false,
                        error = e.message ?: "Scan failed",
                    )
                }
            }
        }
    }

    fun toggleFavorite(photo: Photo) {
        val path = photo.path
        val favorite = !favorites.contains(path)
        viewModelScope.launch {
            try {
                withContext(Dispatchers.IO) {
                    database.setFavorite(path, favorite)
                }
                favorites = if (favorite) favorites + path else favorites - path
                refreshPhotos()
            } catch (e: Exception) {
                reportError("Could not save favorite", e)
            }
        }
    }

    fun setRotation(photo: Photo, quarterTurns: Int) {
        val turns = normalizeRotation(quarterTurns)
        viewModelScope.launch {
            try {
                withContext(Dispatchers.IO) {
                    database.setRotationOverride(photo.path, turns)
                }
                rotationOverrides = if (turns == 0) {
                    rotationOverrides - photo.path
                } else {
                    rotationOverrides + (photo.path to turns)
                }
                refreshPhotos()
            } catch (e: Exception) {
                reportError("Could not save rotation", e)
            }
        }
    }

    fun saveNotes(path: String, tags: List<String>, comment: String) {
        val cleanTags = tags.map { it.trim() }.filter { it.isNotEmpty() }.distinct()
        val cleanComment = comment.trim()
        viewModelScope.launch {
            try {
                withContext(Dispatchers.IO) {
                    database.saveNotes(path, cleanTags, cleanComment)
                }
                notes = if (cleanTags.isEmpty() && cleanComment.isEmpty()) {
                    notes - path
                } else {
                    notes + (path to PhotoNotes(tags = cleanTags, comment = cleanComment))
                }
                refreshPhotos()
            } catch (e: Exception) {
                reportError("Could not save tags and comment", e)
            }
        }
    }

    fun setDateTaken(photo: Photo, dateMillis: Long?) {
        viewModelScope.launch {
            try {
                withContext(Dispatchers.IO) {
                    database.setDateOverride(photo.path, dateMillis)
                }
                dateOverrides = if (dateMillis == null) {
                    dateOverrides - photo.path
                } else {
                    dateOverrides + (photo.path to dateMillis)
                }
                refreshPhotos()
            } catch (e: Exception) {
                reportError("Could not save date", e)
            }
        }
    }

    suspend fun thumbnail(photo: Photo): File? = thumbnails.get(photo)
}
