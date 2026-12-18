package com.photoalbum.photo_gallery.ui

import android.net.Uri
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.rememberTransformableState
import androidx.compose.foundation.gestures.transformable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.requiredSize
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.pager.HorizontalPager
import androidx.compose.foundation.pager.rememberPagerState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ArrowBack
import androidx.compose.material.icons.filled.Favorite
import androidx.compose.material.icons.filled.FavoriteBorder
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.outlined.BrokenImage
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DatePicker
import androidx.compose.material3.DatePickerDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberDatePickerState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.media3.common.MediaItem
import androidx.media3.common.PlaybackException
import androidx.media3.common.Player
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.ui.AspectRatioFrameLayout
import androidx.media3.ui.PlayerView
import coil.compose.AsyncImage
import coil.request.CachePolicy
import coil.request.ImageRequest
import com.photoalbum.photo_gallery.data.Photo
import java.io.File
import java.time.Instant
import java.time.ZoneId
import java.time.ZoneOffset

private enum class ImageLoadState { Loading, Success, Error }

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun PhotoViewerScreen(
    photos: List<Photo>,
    initialIndex: Int,
    onClose: () -> Unit,
    onToggleFavorite: (Photo) -> Unit,
    onSetRotation: (Photo, Int) -> Unit,
    onSaveNotes: (String, List<String>, String) -> Unit,
    onSetDate: (Photo, Long?) -> Unit,
) {
    BackHandler(onBack = onClose)

    if (photos.isEmpty()) {
        Box(modifier = Modifier.fillMaxSize().background(Color.Black))
        return
    }

    val safeInitial = initialIndex.coerceIn(0, photos.lastIndex)
    val pagerState = rememberPagerState(initialPage = safeInitial) { photos.size }
    var overlayVisible by remember { mutableStateOf(true) }
    var currentZoomed by remember { mutableStateOf(false) }
    var menuExpanded by remember { mutableStateOf(false) }
    var showNotesDialog by remember { mutableStateOf(false) }
    var showDateDialog by remember { mutableStateOf(false) }

    LaunchedEffect(pagerState.currentPage) {
        currentZoomed = false
        menuExpanded = false
        showNotesDialog = false
        showDateDialog = false
    }

    Box(modifier = Modifier.fillMaxSize().background(Color.Black)) {
        HorizontalPager(
            state = pagerState,
            userScrollEnabled = !currentZoomed,
            modifier = Modifier.fillMaxSize(),
        ) { page ->
            val photo = photos[page]
            val isActive = page == pagerState.currentPage &&
                !pagerState.isScrollInProgress
            if (photo.isVideo) {
                VideoPage(photo = photo, isActive = isActive)
            } else {
                ZoomablePhoto(
                    photo = photo,
                    isActive = isActive,
                    onTap = { overlayVisible = !overlayVisible },
                    onZoomChanged = { zoomed ->
                        if (page == pagerState.currentPage) {
                            currentZoomed = zoomed
                        }
                    },
                )
            }
        }

        val currentPhoto = photos.getOrNull(pagerState.currentPage)
        val showBar = overlayVisible || currentPhoto?.isVideo == true
        if (showBar && currentPhoto != null) {
            Row(
                modifier = Modifier
                    .align(Alignment.TopCenter)
                    .fillMaxWidth()
                    .background(Color.Black.copy(alpha = 0.55f))
                    .statusBarsPadding()
                    .padding(horizontal = 4.dp, vertical = 2.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                IconButton(onClick = onClose) {
                    Icon(
                        imageVector = Icons.Default.ArrowBack,
                        contentDescription = "Back",
                        tint = Color.White,
                    )
                }
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = "${pagerState.currentPage + 1} / ${photos.size}",
                        color = Color.White,
                        style = MaterialTheme.typography.titleSmall,
                        maxLines = 1,
                    )
                    Text(
                        text = currentPhoto.name,
                        color = Color.White.copy(alpha = 0.7f),
                        style = MaterialTheme.typography.bodySmall,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
                IconButton(onClick = { onToggleFavorite(currentPhoto) }) {
                    Icon(
                        imageVector = if (currentPhoto.isFavorite) {
                            Icons.Default.Favorite
                        } else {
                            Icons.Default.FavoriteBorder
                        },
                        contentDescription = if (currentPhoto.isFavorite) {
                            "Remove favorite"
                        } else {
                            "Add favorite"
                        },
                        tint = if (currentPhoto.isFavorite) {
                            Color(0xFFFF5252)
                        } else {
                            Color.White
                        },
                    )
                }
                Box {
                    IconButton(onClick = { menuExpanded = true }) {
                        Icon(
                            imageVector = Icons.Default.MoreVert,
                            contentDescription = "More actions",
                            tint = Color.White,
                        )
                    }
                    DropdownMenu(
                        expanded = menuExpanded,
                        onDismissRequest = { menuExpanded = false },
                    ) {
                        DropdownMenuItem(
                            text = { Text("Rotate left") },
                            onClick = {
                                menuExpanded = false
                                onSetRotation(currentPhoto, currentPhoto.rotation - 1)
                            },
                        )
                        DropdownMenuItem(
                            text = { Text("Rotate right") },
                            onClick = {
                                menuExpanded = false
                                onSetRotation(currentPhoto, currentPhoto.rotation + 1)
                            },
                        )
                        DropdownMenuItem(
                            text = { Text("Tags & comment") },
                            onClick = {
                                menuExpanded = false
                                showNotesDialog = true
                            },
                        )
                        DropdownMenuItem(
                            text = { Text("Change date") },
                            onClick = {
                                menuExpanded = false
                                showDateDialog = true
                            },
                        )
                        if (currentPhoto.hasDateOverride) {
                            DropdownMenuItem(
                                text = { Text("Clear date override") },
                                onClick = {
                                    menuExpanded = false
                                    onSetDate(currentPhoto, null)
                                },
                            )
                        }
                    }
                }
            }
        }
    }

    val activePhoto = photos.getOrNull(pagerState.currentPage)
    if (showNotesDialog && activePhoto != null) {
        NotesDialog(
            photo = activePhoto,
            onDismiss = { showNotesDialog = false },
            onSave = { tags, comment ->
                onSaveNotes(activePhoto.path, tags, comment)
                showNotesDialog = false
            },
        )
    }
    if (showDateDialog && activePhoto != null) {
        DateDialog(
            photo = activePhoto,
            onDismiss = { showDateDialog = false },
            onSave = { dateMillis ->
                onSetDate(activePhoto, dateMillis)
                showDateDialog = false
            },
        )
    }
}

@Composable
private fun NotesDialog(
    photo: Photo,
    onDismiss: () -> Unit,
    onSave: (List<String>, String) -> Unit,
) {
    var tagsText by remember(photo.path) { mutableStateOf(photo.tags.joinToString(", ")) }
    var comment by remember(photo.path) { mutableStateOf(photo.comment) }

    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Tags and comment") },
        text = {
            Column {
                OutlinedTextField(
                    value = tagsText,
                    onValueChange = { tagsText = it },
                    label = { Text("Tags (comma separated)") },
                    singleLine = true,
                    modifier = Modifier.fillMaxWidth(),
                )
                Spacer(Modifier.height(8.dp))
                OutlinedTextField(
                    value = comment,
                    onValueChange = { comment = it },
                    label = { Text("Comment") },
                    minLines = 3,
                    maxLines = 5,
                    modifier = Modifier.fillMaxWidth(),
                )
            }
        },
        confirmButton = {
            TextButton(
                onClick = {
                    val tags = tagsText
                        .split(',')
                        .map { it.trim() }
                        .filter { it.isNotEmpty() }
                    onSave(tags, comment)
                },
            ) {
                Text("Save")
            }
        },
        dismissButton = {
            TextButton(onClick = onDismiss) {
                Text("Cancel")
            }
        },
    )
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun DateDialog(
    photo: Photo,
    onDismiss: () -> Unit,
    onSave: (Long?) -> Unit,
) {
    val currentDate = photo.dateTaken ?: photo.modifiedAt
    val initialMillis = remember(photo.path, currentDate) {
        localDateToUtcMillis(currentDate)
    }
    val datePickerState = rememberDatePickerState(
        initialSelectedDateMillis = initialMillis,
    )

    DatePickerDialog(
        onDismissRequest = onDismiss,
        confirmButton = {
            TextButton(
                onClick = {
                    val selected = datePickerState.selectedDateMillis
                    if (selected != null) {
                        onSave(utcDateToLocalMillis(selected))
                    } else {
                        onDismiss()
                    }
                },
            ) {
                Text("OK")
            }
        },
        dismissButton = {
            TextButton(onClick = onDismiss) {
                Text("Cancel")
            }
        },
    ) {
        DatePicker(state = datePickerState)
    }
}

private fun localDateToUtcMillis(epochMillis: Long): Long {
    val localDate = Instant.ofEpochMilli(epochMillis)
        .atZone(ZoneId.systemDefault())
        .toLocalDate()
    return localDate.atStartOfDay(ZoneOffset.UTC).toInstant().toEpochMilli()
}

private fun utcDateToLocalMillis(utcMillis: Long): Long {
    val date = Instant.ofEpochMilli(utcMillis)
        .atZone(ZoneOffset.UTC)
        .toLocalDate()
    return date.atStartOfDay(ZoneId.systemDefault()).toInstant().toEpochMilli()
}

@Composable
private fun ZoomablePhoto(
    photo: Photo,
    isActive: Boolean,
    onTap: () -> Unit,
    onZoomChanged: (Boolean) -> Unit,
) {
    val context = LocalContext.current
    val density = LocalDensity.current
    val rotationTurns = ((photo.rotation % 4) + 4) % 4
    val rotatedOdd = rotationTurns % 2 == 1
    var scale by remember(photo.path, rotationTurns) { mutableStateOf(1f) }
    var offset by remember(photo.path, rotationTurns) { mutableStateOf(Offset.Zero) }
    var containerSize by remember { mutableStateOf(IntSize.Zero) }
    var loadState by remember(photo.path) {
        mutableStateOf(ImageLoadState.Loading)
    }

    fun clampOffset(candidate: Offset, currentScale: Float): Offset {
        if (containerSize.width <= 0 || containerSize.height <= 0) {
            return Offset.Zero
        }
        val baseRatio = if (photo.aspectRatio.isFinite() && photo.aspectRatio > 0.05) {
            photo.aspectRatio.toFloat()
        } else {
            1f
        }
        val imageRatio = if (rotatedOdd) 1f / baseRatio else baseRatio
        val containerRatio = containerSize.width.toFloat() / containerSize.height.toFloat()
        val displayedWidth = if (imageRatio > containerRatio) {
            containerSize.width.toFloat()
        } else {
            containerSize.height.toFloat() * imageRatio
        }
        val displayedHeight = if (imageRatio > containerRatio) {
            containerSize.width.toFloat() / imageRatio
        } else {
            containerSize.height.toFloat()
        }
        val maxX = (displayedWidth * currentScale - containerSize.width).coerceAtLeast(0f) / 2f
        val maxY = (displayedHeight * currentScale - containerSize.height).coerceAtLeast(0f) / 2f
        return Offset(
            candidate.x.coerceIn(-maxX, maxX),
            candidate.y.coerceIn(-maxY, maxY),
        )
    }

    fun resetZoom(notify: Boolean) {
        scale = 1f
        offset = Offset.Zero
        if (notify) onZoomChanged(false)
    }

    LaunchedEffect(photo.path, rotationTurns) {
        onZoomChanged(false)
    }

    LaunchedEffect(isActive, photo.path, rotationTurns) {
        if (!isActive && (scale != 1f || offset != Offset.Zero)) {
            resetZoom(notify = true)
        }
    }

    val transformableState = rememberTransformableState { zoomChange, panChange, _ ->
        val newScale = (scale * zoomChange).coerceIn(1f, 5f)
        if (newScale <= 1.01f) {
            scale = 1f
            offset = Offset.Zero
            onZoomChanged(false)
        } else {
            scale = newScale
            offset = clampOffset(offset + panChange, newScale)
            onZoomChanged(true)
        }
    }

    val imageModifier = if (rotatedOdd && containerSize.width > 0 && containerSize.height > 0) {
        Modifier.requiredSize(
            width = with(density) { containerSize.height.toDp() },
            height = with(density) { containerSize.width.toDp() },
        )
    } else {
        Modifier.fillMaxSize()
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .clipToBounds()
            .onSizeChanged { containerSize = it }
            .pointerInput(photo.path) {
                detectTapGestures(
                    onTap = { onTap() },
                    onDoubleTap = {
                        val zoomIn = scale <= 1.01f
                        scale = if (zoomIn) 2.5f else 1f
                        offset = Offset.Zero
                        onZoomChanged(zoomIn)
                    },
                )
            }
            .transformable(state = transformableState),
        contentAlignment = Alignment.Center,
    ) {
        AsyncImage(
            model = ImageRequest.Builder(context)
                .data(File(photo.path))
                .diskCachePolicy(CachePolicy.DISABLED)
                .crossfade(false)
                .build(),
            contentDescription = photo.name,
            contentScale = ContentScale.Fit,
            onLoading = { loadState = ImageLoadState.Loading },
            onSuccess = { loadState = ImageLoadState.Success },
            onError = { loadState = ImageLoadState.Error },
            modifier = imageModifier.graphicsLayer {
                rotationZ = rotationTurns * 90f
                scaleX = scale
                scaleY = scale
                translationX = offset.x
                translationY = offset.y
            },
        )

        when (loadState) {
            ImageLoadState.Loading -> {
                CircularProgressIndicator(color = Color.White)
            }
            ImageLoadState.Error -> {
                Column(
                    horizontalAlignment = Alignment.CenterHorizontally,
                    modifier = Modifier.padding(24.dp),
                ) {
                    Icon(
                        imageVector = Icons.Outlined.BrokenImage,
                        contentDescription = null,
                        tint = Color.White.copy(alpha = 0.54f),
                        modifier = Modifier.size(64.dp),
                    )
                    Spacer(Modifier.height(12.dp))
                    Text(
                        text = "Cannot display this file",
                        color = Color.White.copy(alpha = 0.7f),
                        style = MaterialTheme.typography.bodyMedium,
                    )
                }
            }
            ImageLoadState.Success -> Unit
        }
    }
}

@Composable
private fun VideoPage(
    photo: Photo,
    isActive: Boolean,
) {
    if (!isActive) {
        Box(
            modifier = Modifier.fillMaxSize().background(Color.Black),
            contentAlignment = Alignment.Center,
        ) {
            Icon(
                imageVector = Icons.Default.PlayArrow,
                contentDescription = null,
                tint = Color.White.copy(alpha = 0.38f),
                modifier = Modifier.size(64.dp),
            )
        }
        return
    }

    val context = LocalContext.current
    var playerError by remember(photo.path) { mutableStateOf(false) }
    val player = remember(photo.path) { ExoPlayer.Builder(context).build() }

    DisposableEffect(player, photo.path) {
        val listener = object : Player.Listener {
            override fun onPlayerError(error: PlaybackException) {
                playerError = true
                player.pause()
            }
        }
        player.addListener(listener)
        player.setMediaItem(MediaItem.fromUri(Uri.fromFile(File(photo.path))))
        player.prepare()
        player.playWhenReady = true
        onDispose {
            player.removeListener(listener)
            player.release()
        }
    }

    if (playerError) {
        Box(
            modifier = Modifier.fillMaxSize().background(Color.Black),
            contentAlignment = Alignment.Center,
        ) {
            Column(
                horizontalAlignment = Alignment.CenterHorizontally,
                modifier = Modifier.padding(24.dp),
            ) {
                Icon(
                    imageVector = Icons.Outlined.BrokenImage,
                    contentDescription = null,
                    tint = Color.White.copy(alpha = 0.54f),
                    modifier = Modifier.size(64.dp),
                )
                Spacer(Modifier.height(12.dp))
                Text(
                    text = "Cannot play this video",
                    color = Color.White.copy(alpha = 0.7f),
                    style = MaterialTheme.typography.bodyMedium,
                )
            }
        }
    } else {
        AndroidView(
            factory = { ctx ->
                val videoPlayer = player
                PlayerView(ctx).apply {
                    useController = true
                    keepScreenOn = true
                    resizeMode = AspectRatioFrameLayout.RESIZE_MODE_FIT
                    this.player = videoPlayer
                }
            },
            update = { view ->
                view.player = player
            },
            onRelease = { view ->
                view.player = null
            },
            modifier = Modifier.fillMaxSize(),
        )
    }
}
