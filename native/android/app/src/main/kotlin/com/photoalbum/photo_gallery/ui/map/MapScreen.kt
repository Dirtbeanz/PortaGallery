package com.photoalbum.photo_gallery.ui.map

import android.graphics.BitmapFactory
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTransformGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.photoalbum.photo_gallery.data.model.PhotoItem
import com.photoalbum.photo_gallery.platform.AndroidOsmTiles
import com.photoalbum.photo_gallery.ui.GalleryUiState
import java.io.File
import kotlin.math.roundToInt
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.sync.Semaphore
import kotlinx.coroutines.sync.withPermit
import kotlinx.coroutines.withContext

internal object MapTestTags {
    const val MAP = "map-canvas"
    const val MARKER = "map-marker"
    const val BACK = "map-back"
    const val RESCAN = "map-rescan"
    const val PROGRESS = "map-progress"
    const val EMPTY = "map-empty"
}

data class MapActions(
    val onBack: () -> Unit = {},
    val onRescan: () -> Unit = {},
    val onPhotoClick: (PhotoItem) -> Unit = {},
    val onVisiblePhotos: (List<PhotoItem>) -> Unit = {},
)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun MapContent(
    state: GalleryUiState,
    actions: MapActions,
    modifier: Modifier = Modifier,
    thumbnails: Map<String, File> = emptyMap(),
    tileLoader: suspend (z: Int, x: Int, y: Int) -> ImageBitmap? = { z, x, y ->
        AndroidOsmTiles.fetchTile(z, x, y)
    },
) {
    Scaffold(
        modifier = modifier,
        containerColor = MaterialTheme.colorScheme.background,
        topBar = {
            TopAppBar(
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor = MaterialTheme.colorScheme.background,
                ),
                navigationIcon = {
                    Box(
                        modifier = Modifier.clickable(onClick = actions.onBack)
                            .padding(horizontal = 12.dp, vertical = 10.dp)
                            .testTag(MapTestTags.BACK),
                    ) { Text("←", fontSize = 20.sp, color = MaterialTheme.colorScheme.onSurface) }
                },
                title = { Text("Map") },
                actions = {
                    Box(
                        modifier = Modifier.clickable(enabled = !state.mapScanning, onClick = actions.onRescan)
                            .padding(horizontal = 12.dp, vertical = 10.dp)
                            .testTag(MapTestTags.RESCAN),
                    ) { Text("↻", fontSize = 18.sp, color = MaterialTheme.colorScheme.primary) }
                },
            )
        },
    ) { padding ->
        Box(Modifier.fillMaxSize().padding(padding)) {
            if (state.mapScanning) {
                LinearProgressIndicator(
                    modifier = Modifier.fillMaxWidth().testTag(MapTestTags.PROGRESS),
                )
            }
            if (state.mapPoints.isEmpty() && !state.mapScanning) {
                Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                    Text(
                        text = "No photos with location data",
                        modifier = Modifier.testTag(MapTestTags.EMPTY),
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            } else {
                MapViewport(state, actions, thumbnails, tileLoader)
            }
        }
    }
}

@Composable
private fun MapViewport(
    state: GalleryUiState,
    actions: MapActions,
    thumbnails: Map<String, File>,
    tileLoader: suspend (z: Int, x: Int, y: Int) -> ImageBitmap?,
) {
    val density = LocalDensity.current
    val centerState = remember { mutableStateOf(GeoCoord(20.0, 0.0)) }
    val zoomState = remember { mutableStateOf(4.0) }
    var focused by remember { mutableStateOf(false) }

    LaunchedEffect(state.mapPoints) {
        if (!focused && state.mapPoints.isNotEmpty()) {
            val first = state.mapPoints.first()
            centerState.value = GeoCoord(first.lat, first.lon)
            zoomState.value = 6.0
            focused = true
        }
    }

    BoxWithConstraints(
        modifier = Modifier.fillMaxSize().background(Color(0xFF1B1B1F))
            .testTag(MapTestTags.MAP)
            .pointerInput(Unit) {
                detectTransformGestures { centroid, pan, zoomChange, _ ->
                    val widthPx = size.width.toDouble()
                    val heightPx = size.height.toDouble()
                    val oldZoom = zoomState.value
                    val newZoom = MapProjection.clampZoom(oldZoom * zoomChange)
                    var center = MapProjection.zoomAround(
                        centerState.value, oldZoom, newZoom,
                        centroid.x.toDouble(), centroid.y.toDouble(), widthPx, heightPx,
                    )
                    center = MapProjection.pan(center, pan.x.toDouble(), pan.y.toDouble(), newZoom)
                    centerState.value = center
                    zoomState.value = newZoom
                }
            },
    ) {
        val widthPx = constraints.maxWidth.toFloat()
        val heightPx = constraints.maxHeight.toFloat()
        val center = centerState.value
        val zoom = zoomState.value
        val tiles = remember(center, zoom, widthPx, heightPx) {
            MapProjection.visibleTiles(center, zoom, widthPx.toDouble(), heightPx.toDouble())
        }
        val clusters = remember(state.mapPoints, center, zoom, widthPx, heightPx) {
            MapClusters.build(
                state.mapPoints, center, zoom,
                widthPx.toDouble(), heightPx.toDouble(),
            )
        }
        val leaders = remember(clusters, state.mapPoints) {
            clusters.mapNotNull { cluster ->
                state.mapPoints.getOrNull(cluster.leaderIndex)?.photo
            }.distinctBy { it.path }
        }
        LaunchedEffect(leaders) {
            actions.onVisiblePhotos(leaders)
        }
        val bitmaps = remember { mutableStateMapOf<MapTile, ImageBitmap>() }
        LaunchedEffect(tiles) {
            val pending = tiles.filter { !bitmaps.containsKey(it) }
            if (pending.isEmpty()) return@LaunchedEffect
            coroutineScope {
                val gate = Semaphore(6)
                pending.map { tile ->
                    async {
                        val bitmap = try {
                            gate.withPermit { tileLoader(tile.zoom, tile.x, tile.y) }
                        } catch (_: Exception) {
                            null
                        }
                        if (bitmap != null) bitmaps[tile] = bitmap
                    }
                }.awaitAll()
            }
        }

        for (tile in tiles) {
            val bitmap = bitmaps[tile] ?: continue
            val (pos, tilePx) = MapProjection.tileRect(
                tile, center, zoom, widthPx.toDouble(), heightPx.toDouble(),
            )
            val sizeDp = (tilePx / density.density).dp
            Image(
                bitmap = bitmap,
                contentDescription = null,
                contentScale = ContentScale.FillBounds,
                modifier = Modifier.offset {
                    IntOffset(pos.x.roundToInt(), pos.y.roundToInt())
                }.size(sizeDp),
            )
        }

        for (cluster in clusters) {
            val point = state.mapPoints.getOrNull(cluster.leaderIndex) ?: continue
            val onScreen = cluster.screen
            val count = cluster.count
            val sizeDp = if (count > 1) 46.dp else 40.dp
            val half = (if (count > 1) 23f else 20f) * density.density
            key(cluster.leaderIndex) {
                Box(
                    modifier = Modifier
                        .offset {
                            IntOffset(
                                (onScreen.x - half).roundToInt(),
                                (onScreen.y - half).roundToInt(),
                            )
                        }
                        .size(sizeDp)
                        .clickable {
                            if (count == 1) {
                                actions.onPhotoClick(point.photo)
                            } else if (zoom < MapProjection.MAX_ZOOM - 1.0) {
                                centerState.value = GeoCoord(point.lat, point.lon)
                                zoomState.value = MapProjection.clampZoom(zoom + 2.0)
                            } else {
                                actions.onPhotoClick(point.photo)
                            }
                        }
                        .testTag(MapTestTags.MARKER),
                ) {
                    Box(
                        modifier = Modifier
                            .fillMaxSize()
                            .clip(RoundedCornerShape(10.dp))
                            .background(MaterialTheme.colorScheme.secondaryContainer)
                            .border(2.dp, Color.White, RoundedCornerShape(10.dp)),
                        contentAlignment = Alignment.Center,
                    ) {
                        val thumbnail = thumbnails[point.photo.path]
                        if (thumbnail != null) {
                            val bitmap by produceState<ImageBitmap?>(initialValue = null, thumbnail.path) {
                                value = withContext(Dispatchers.IO) {
                                    try {
                                        BitmapFactory.decodeFile(thumbnail.path)?.asImageBitmap()
                                    } catch (_: Exception) {
                                        null
                                    }
                                }
                            }
                            val image = bitmap
                            if (image != null) {
                                Image(
                                    bitmap = image,
                                    contentDescription = point.photo.name,
                                    contentScale = ContentScale.Crop,
                                    modifier = Modifier.fillMaxSize(),
                                )
                            } else {
                                MapMarkerFallback(count)
                            }
                        } else {
                            MapMarkerFallback(count)
                        }
                    }
                    if (count > 1) {
                        Box(
                            modifier = Modifier
                                .align(Alignment.TopEnd)
                                .offset(x = 4.dp, y = (-4).dp)
                                .background(MaterialTheme.colorScheme.primary, CircleShape)
                                .padding(horizontal = 5.dp, vertical = 1.dp),
                        ) {
                            Text(
                                text = if (count > 99) "99+" else "$count",
                                color = MaterialTheme.colorScheme.onPrimary,
                                fontSize = 9.sp,
                                fontWeight = FontWeight.Bold,
                            )
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun MapMarkerFallback(count: Int) {
    Text(
        text = if (count > 1) "$count" else "▣",
        color = MaterialTheme.colorScheme.onSecondaryContainer,
        fontSize = if (count > 1) 14.sp else 18.sp,
        fontWeight = FontWeight.SemiBold,
    )
}
