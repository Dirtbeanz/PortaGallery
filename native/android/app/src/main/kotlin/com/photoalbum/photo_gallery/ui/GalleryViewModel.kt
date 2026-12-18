package com.photoalbum.photo_gallery.ui

import android.app.Application
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.photoalbum.photo_gallery.data.AppConfig
import com.photoalbum.photo_gallery.data.ConfigStore
import com.photoalbum.photo_gallery.data.GalleryDatabase
import com.photoalbum.photo_gallery.data.Photo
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
    private val configStore = ConfigStore(application)
    private val database = GalleryDatabase(application)
    private val thumbnails = ThumbnailStore(application)

    private val _state = MutableStateFlow(GalleryUiState())
    val state: StateFlow<GalleryUiState> = _state.asStateFlow()

    private var scanJob: Job? = null

    init {
        loadLibrary()
    }

    private fun loadLibrary() {
        viewModelScope.launch {
            val config = withContext(Dispatchers.IO) { configStore.load() }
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
                    photos = cached,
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
                _state.update {
                    it.copy(
                        configured = true,
                        libraryPath = path,
                        photos = photos,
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

    suspend fun thumbnail(photo: Photo): File? = thumbnails.get(photo)
}
