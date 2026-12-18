package com.photoalbum.photo_gallery.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Favorite
import androidx.compose.material.icons.filled.FavoriteBorder
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.outlined.FolderOpen
import androidx.compose.material.icons.outlined.Image
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.viewmodel.compose.viewModel
import java.io.File

@Composable
fun GalleryApp(viewModel: GalleryViewModel = viewModel()) {
    val state by viewModel.state.collectAsStateWithLifecycle()
    if (!state.configured) {
        SetupScreen(
            error = state.error,
            onPick = viewModel::chooseLibrary,
        )
    } else {
        LibraryScreen(
            state = state,
            viewModel = viewModel,
        )
    }
}

@Composable
private fun SetupScreen(
    error: String?,
    onPick: (String) -> Unit,
) {
    var showPicker by remember { mutableStateOf(false) }
    Surface(modifier = Modifier.fillMaxSize()) {
        Column(
            modifier = Modifier
                .fillMaxSize()
                .padding(32.dp),
            verticalArrangement = Arrangement.Center,
            horizontalAlignment = Alignment.CenterHorizontally,
        ) {
            Icon(
                imageVector = Icons.Outlined.Image,
                contentDescription = null,
                tint = MaterialTheme.colorScheme.primary,
                modifier = Modifier.size(88.dp),
            )
            Spacer(Modifier.height(20.dp))
            Text(
                text = "PortaGallery",
                style = MaterialTheme.typography.headlineMedium,
            )
            Spacer(Modifier.height(10.dp))
            Text(
                text = "Choose the folder on your phone or USB drive that contains your photos.",
                style = MaterialTheme.typography.bodyMedium,
                textAlign = TextAlign.Center,
            )
            if (error != null) {
                Spacer(Modifier.height(16.dp))
                Text(
                    text = error,
                    color = MaterialTheme.colorScheme.error,
                    style = MaterialTheme.typography.bodySmall,
                    textAlign = TextAlign.Center,
                )
            }
            Spacer(Modifier.height(28.dp))
            Button(onClick = { showPicker = true }) {
                Text("Choose folder")
            }
        }
    }
    if (showPicker) {
        FolderPickerDialog(
            onDismiss = { showPicker = false },
            onPick = { path ->
                showPicker = false
                onPick(path)
            },
        )
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun LibraryScreen(
    state: GalleryUiState,
    viewModel: GalleryViewModel,
) {
    var showPicker by remember { mutableStateOf(false) }
    var viewerIndex by remember { mutableStateOf<Int?>(null) }
    var favoritesOnly by remember { mutableStateOf(false) }
    val libraryPath = state.libraryPath.orEmpty()
    val folderName = File(libraryPath).name.ifEmpty { libraryPath }
    val displayedPhotos = remember(state.photos, favoritesOnly) {
        if (favoritesOnly) state.photos.filter { it.isFavorite } else state.photos
    }

    Box(modifier = Modifier.fillMaxSize()) {
    Scaffold(
        topBar = {
            TopAppBar(
                title = {
                    Text(
                        text = folderName,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                },
                actions = {
                    IconButton(onClick = { favoritesOnly = !favoritesOnly }) {
                        Icon(
                            imageVector = if (favoritesOnly) {
                                Icons.Default.Favorite
                            } else {
                                Icons.Default.FavoriteBorder
                            },
                            contentDescription = if (favoritesOnly) {
                                "Show all photos"
                            } else {
                                "Show favorites"
                            },
                        )
                    }
                    IconButton(onClick = { viewModel.rescan() }) {
                        Icon(
                            imageVector = Icons.Default.Refresh,
                            contentDescription = "Rescan library",
                        )
                    }
                    IconButton(onClick = { showPicker = true }) {
                        Icon(
                            imageVector = Icons.Outlined.FolderOpen,
                            contentDescription = "Change folder",
                        )
                    }
                },
            )
        },
    ) { innerPadding ->
        Column(
            modifier = Modifier
                .fillMaxSize()
                .padding(innerPadding),
        ) {
            if (state.isScanning) {
                LinearProgressIndicator(modifier = Modifier.fillMaxWidth())
            }
            state.error?.let { message ->
                Surface(
                    color = MaterialTheme.colorScheme.errorContainer,
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Text(
                        text = message,
                        color = MaterialTheme.colorScheme.onErrorContainer,
                        style = MaterialTheme.typography.bodySmall,
                        modifier = Modifier.padding(horizontal = 16.dp, vertical = 10.dp),
                    )
                }
            }

            Box(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxWidth(),
            ) {
                when {
                    state.photos.isEmpty() && state.isScanning -> {
                        Box(
                            modifier = Modifier.fillMaxSize(),
                            contentAlignment = Alignment.Center,
                        ) {
                            Text(
                                text = "Scanning photos…",
                                style = MaterialTheme.typography.bodyMedium,
                            )
                        }
                    }
                    displayedPhotos.isEmpty() -> {
                        Column(
                            modifier = Modifier
                                .fillMaxSize()
                                .padding(32.dp),
                            verticalArrangement = Arrangement.Center,
                            horizontalAlignment = Alignment.CenterHorizontally,
                        ) {
                            Icon(
                                imageVector = if (favoritesOnly) {
                                    Icons.Default.FavoriteBorder
                                } else {
                                    Icons.Outlined.Image
                                },
                                contentDescription = null,
                                tint = MaterialTheme.colorScheme.onSurfaceVariant,
                                modifier = Modifier.size(72.dp),
                            )
                            Spacer(Modifier.height(12.dp))
                            Text(
                                text = if (favoritesOnly) {
                                    "No favorites yet."
                                } else {
                                    "No photos found in this folder."
                                },
                                style = MaterialTheme.typography.bodyMedium,
                                textAlign = TextAlign.Center,
                            )
                        }
                    }
                    else -> {
                        JustifiedPhotoGrid(
                            photos = displayedPhotos,
                            viewModel = viewModel,
                            modifier = Modifier.fillMaxSize(),
                            onPhotoClick = { _, index -> viewerIndex = index },
                        )
                    }
                }
            }
        }
    }
        val openIndex = viewerIndex
        if (openIndex != null && openIndex in displayedPhotos.indices) {
            PhotoViewerScreen(
                photos = displayedPhotos,
                initialIndex = openIndex,
                onClose = { viewerIndex = null },
                onToggleFavorite = viewModel::toggleFavorite,
                onSetRotation = viewModel::setRotation,
                onSaveNotes = viewModel::saveNotes,
                onSetDate = viewModel::setDateTaken,
            )
        }
    }

    if (showPicker) {
        FolderPickerDialog(
            onDismiss = { showPicker = false },
            onPick = { path ->
                showPicker = false
                viewModel.chooseLibrary(path)
            },
        )
    }
}
