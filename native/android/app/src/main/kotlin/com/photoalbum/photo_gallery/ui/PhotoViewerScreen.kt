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
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.pager.HorizontalPager
import androidx.compose.foundation.pager.rememberPagerState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ArrowBack
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.outlined.BrokenImage
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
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

private enum class ImageLoadState { Loading, Success, Error }

@Composable
fun PhotoViewerScreen(
    photos: List<Photo>,
    initialIndex: Int,
    onClose: () -> Unit,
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

    LaunchedEffect(pagerState.currentPage) {
        currentZoomed = false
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
                        color = Color.White70,
                        style = MaterialTheme.typography.bodySmall,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
                Spacer(modifier = Modifier.size(8.dp))
            }
        }
    }
}

@Composable
private fun ZoomablePhoto(
    photo: Photo,
    isActive: Boolean,
    onTap: () -> Unit,
    onZoomChanged: (Boolean) -> Unit,
) {
    val context = LocalContext.current
    var scale by remember(photo.path) { mutableStateOf(1f) }
    var offset by remember(photo.path) { mutableStateOf(Offset.Zero) }
    var containerSize by remember { mutableStateOf(IntSize.Zero) }
    var loadState by remember(photo.path) {
        mutableStateOf(ImageLoadState.Loading)
    }

    fun clampOffset(candidate: Offset, currentScale: Float): Offset {
        if (containerSize.width <= 0 || containerSize.height <= 0) {
            return Offset.Zero
        }
        val imageRatio = if (photo.aspectRatio.isFinite() && photo.aspectRatio > 0.05) {
            photo.aspectRatio.toFloat()
        } else {
            1f
        }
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

    LaunchedEffect(isActive, photo.path) {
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
            modifier = Modifier
                .fillMaxSize()
                .graphicsLayer {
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
                        tint = Color.White54,
                        modifier = Modifier.size(64.dp),
                    )
                    Spacer(modifier = Modifier.height(12.dp))
                    Text(
                        text = "Cannot display this file",
                        color = Color.White70,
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
                tint = Color.White38,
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
                    tint = Color.White54,
                    modifier = Modifier.size(64.dp),
                )
                Spacer(modifier = Modifier.height(12.dp))
                Text(
                    text = "Cannot play this video",
                    color = Color.White70,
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
