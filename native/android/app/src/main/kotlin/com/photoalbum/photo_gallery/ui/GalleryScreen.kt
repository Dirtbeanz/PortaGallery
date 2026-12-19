package com.photoalbum.photo_gallery.ui

import android.graphics.BitmapFactory
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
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
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.viewmodel.compose.viewModel
import com.photoalbum.photo_gallery.AppFiles
import com.photoalbum.photo_gallery.data.model.PhotoItem
import com.photoalbum.photo_gallery.ui.grid.GridAnchor
import com.photoalbum.photo_gallery.ui.grid.GridLayout
import com.photoalbum.photo_gallery.ui.grid.GridRow
import com.photoalbum.photo_gallery.ui.grid.JustifiedLayout
import com.photoalbum.photo_gallery.ui.grid.SortField
import com.photoalbum.photo_gallery.ui.grid.SortMode
import com.photoalbum.photo_gallery.ui.grid.SortOrder
import com.photoalbum.photo_gallery.ui.grid.VisibleItemsPlanner
import com.photoalbum.photo_gallery.ui.grid.ZoomAnchor
import com.photoalbum.photo_gallery.ui.grid.ZoomLevels
import com.photoalbum.photo_gallery.ui.viewer.ViewerActions
import com.photoalbum.photo_gallery.ui.viewer.ViewerContent
import com.photoalbum.photo_gallery.ui.viewer.ViewerRotation
import java.io.File
import kotlin.math.roundToInt
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext

internal object GridTestTags {
    const val GRID = "gallery-grid"
    const val TILE = "photo-tile"
    const val HEADER = "date-header"
    const val ZOOM_IN = "zoom-in"
    const val ZOOM_OUT = "zoom-out"
    const val SORT = "sort-menu"
    const val INDICATOR = "date-indicator"
    const val EMPTY = "empty-state"
}

/** Callbacks the grid screen sends up. Keeps the UI testable without a ViewModel. */
data class GalleryActions(
    val onSort: (SortMode) -> Unit = {},
    val onZoom: (Int) -> Unit = {},
    val onVisiblePhotos: (List<PhotoItem>) -> Unit = {},
    val onPhotoClick: (PhotoItem) -> Unit = {},
)

@Composable
fun PortaGalleryTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = if (isSystemInDarkTheme()) darkColorScheme() else lightColorScheme(),
        content = content,
    )
}

@Composable
fun GalleryScreen(viewModel: GalleryViewModel = viewModel()) {
    val state by viewModel.state.collectAsState()
    val thumbnails by viewModel.thumbnails.collectAsState()
    val viewer by viewModel.viewer.collectAsState()

    if (viewer != null) {
        ViewerContent(
            state = state,
            viewer = viewer,
            actions = ViewerActions(
                onClose = viewModel::closeViewer,
                onPageChanged = viewModel::onViewerPageChanged,
                onToggleFavorite = viewModel::toggleFavorite,
                onRotate = viewModel::rotateCurrent,
                onDateTaken = viewModel::setDateTaken,
                onDelete = viewModel::deleteCurrentFromViewer,
            ),
        )
    } else {
        GalleryContent(
            state = state,
            thumbnails = thumbnails,
            actions = GalleryActions(
                onSort = viewModel::setSort,
                onZoom = viewModel::setZoom,
                onVisiblePhotos = viewModel::onVisiblePhotos,
                onPhotoClick = viewModel::openViewer,
            ),
        )
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun GalleryContent(
    state: GalleryUiState,
    thumbnails: Map<String, File>,
    actions: GalleryActions,
    modifier: Modifier = Modifier,
) {
    Scaffold(
        modifier = modifier,
        topBar = {
            TopAppBar(
                title = { Text(AppFiles.APP_NAME) },
                actions = {
                    SortMenu(state.sortMode, actions.onSort)
                },
            )
        },
    ) { padding ->
        Box(Modifier.fillMaxSize().padding(padding)) {
            if (state.sections.isEmpty()) {
                Text(
                    text = if (state.isLoading) "Loading…" else "No photos here yet",
                    modifier = Modifier.align(Alignment.Center).testTag(GridTestTags.EMPTY),
                )
            } else {
                GalleryGrid(state, thumbnails, actions)
            }
        }
    }
}

@Composable
private fun SortMenu(sortMode: SortMode, onSort: (SortMode) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        TextButton(onClick = { open = true }, modifier = Modifier.testTag(GridTestTags.SORT)) {
            Text(sortMode.label, color = MaterialTheme.colorScheme.primary)
        }
        DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
            for (field in SortField.values()) {
                for (order in SortOrder.values()) {
                    val mode = SortMode(field, order)
                    DropdownMenuItem(
                        text = { Text(mode.label) },
                        onClick = {
                            open = false
                            onSort(mode)
                        },
                    )
                }
            }
        }
    }
}

@Composable
private fun GalleryGrid(
    state: GalleryUiState,
    thumbnails: Map<String, File>,
    actions: GalleryActions,
) {
    BoxWithConstraints(Modifier.fillMaxSize()) {
        val widthDp = maxWidth.value
        val density = LocalDensity.current
        val rowHeightDp = ZoomLevels.rowHeightDp(state.zoomLevel, widthDp)
        val layout = remember(state.sections, widthDp, rowHeightDp, state.layoutVersion, state.rotationTurns) {
            JustifiedLayout.build(state.sections, widthDp, rowHeightDp) {
                ViewerRotation.displayRatio(it.aspectRatio, state.rotationTurns[it.path] ?: 0)
            }
        }
        val listState = rememberLazyListState()
        var pendingAnchor by remember { mutableStateOf<ZoomAnchor?>(null) }

        val visiblePhotos by remember(layout, state.sections) {
            derivedStateOf {
                val info = listState.layoutInfo
                val first = info.visibleItemsInfo.firstOrNull()?.index
                val last = info.visibleItemsInfo.lastOrNull()?.index
                if (first == null || last == null) {
                    emptyList()
                } else {
                    VisibleItemsPlanner.photosForEntries(layout, state.sections, first, last)
                }
            }
        }
        LaunchedEffect(visiblePhotos) {
            actions.onVisiblePhotos(visiblePhotos)
        }

        val activeLabel by remember(layout, state.sections) {
            derivedStateOf {
                val info = listState.layoutInfo
                val items = info.visibleItemsInfo
                if (items.isEmpty() || layout.entries.isEmpty()) return@derivedStateOf null
                val center = (info.viewportStartOffset + info.viewportEndOffset) / 2
                val item = items.lastOrNull { it.offset <= center } ?: items.first()
                layout.entries.getOrNull(item.index)
                    ?.sectionIndex
                    ?.let { state.sections.getOrNull(it)?.header }
            }
        }
        var indicatorLabel by remember { mutableStateOf<String?>(null) }
        var indicatorVisible by remember { mutableStateOf(false) }
        LaunchedEffect(activeLabel) {
            val label = activeLabel
            if (label != null) {
                indicatorLabel = label
                indicatorVisible = true
                delay(900)
                indicatorVisible = false
            }
        }

        LaunchedEffect(layout, state.sections) {
            val anchor = pendingAnchor ?: return@LaunchedEffect
            pendingAnchor = null
            val target = GridAnchor.restoreTarget(layout, state.sections, anchor) ?: return@LaunchedEffect
            listState.scrollToItem(target.entryIndex, (target.offsetDp * density.density).roundToInt())
        }

        fun currentScrollDp(): Float {
            val info = listState.layoutInfo
            val item = info.visibleItemsInfo.firstOrNull() ?: return 0f
            if (item.index !in layout.entries.indices) return 0f
            return layout.entries[item.index].startDp +
                (item.offset - info.viewportStartOffset) / density.density
        }

        Box(Modifier.fillMaxSize()) {
            LazyColumn(
                state = listState,
                modifier = Modifier.fillMaxSize().testTag(GridTestTags.GRID),
            ) {
                items(
                    count = layout.entries.size,
                    key = { index ->
                        val entry = layout.entries[index]
                        "${entry.sectionIndex}:${entry.rowIndex}"
                    },
                ) { index ->
                    val entry = layout.entries[index]
                    if (entry.isHeader) {
                        DateHeader(state.sections[entry.sectionIndex].header)
                    } else {
                        val row = layout.rowsBySection[entry.sectionIndex][entry.rowIndex]
                        GridRowView(row, thumbnails, state.rotationTurns, actions.onPhotoClick)
                    }
                }
            }

            ZoomControls(
                modifier = Modifier.align(Alignment.BottomEnd).padding(16.dp),
                canZoomOut = state.zoomLevel > ZoomLevels.MIN,
                canZoomIn = state.zoomLevel < ZoomLevels.MAX,
                onZoomOut = {
                    pendingAnchor = GridAnchor.capture(layout, state.sections, currentScrollDp())
                    actions.onZoom(state.zoomLevel - 1)
                },
                onZoomIn = {
                    pendingAnchor = GridAnchor.capture(layout, state.sections, currentScrollDp())
                    actions.onZoom(state.zoomLevel + 1)
                },
            )

            if (indicatorVisible && indicatorLabel != null) {
                Surface(
                    modifier = Modifier.align(Alignment.TopCenter).padding(top = 8.dp)
                        .testTag(GridTestTags.INDICATOR),
                    color = MaterialTheme.colorScheme.primary,
                    shape = RoundedCornerShape(16.dp),
                    tonalElevation = 4.dp,
                ) {
                    Text(
                        text = indicatorLabel!!,
                        modifier = Modifier.padding(horizontal = 14.dp, vertical = 8.dp),
                        color = MaterialTheme.colorScheme.onPrimary,
                        fontWeight = FontWeight.SemiBold,
                        fontSize = 13.sp,
                    )
                }
            }
        }
    }
}

@Composable
private fun ZoomControls(
    modifier: Modifier,
    canZoomOut: Boolean,
    canZoomIn: Boolean,
    onZoomOut: () -> Unit,
    onZoomIn: () -> Unit,
) {
    Surface(modifier = modifier, shape = RoundedCornerShape(24.dp), tonalElevation = 4.dp) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            TextButton(
                onClick = onZoomOut,
                enabled = canZoomOut,
                modifier = Modifier.testTag(GridTestTags.ZOOM_OUT),
            ) { Text("−", fontSize = 20.sp) }
            TextButton(
                onClick = onZoomIn,
                enabled = canZoomIn,
                modifier = Modifier.testTag(GridTestTags.ZOOM_IN),
            ) { Text("+", fontSize = 20.sp) }
        }
    }
}

@Composable
private fun DateHeader(label: String) {
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .height(JustifiedLayout.HEADER_HEIGHT_DP.dp)
            .padding(horizontal = 12.dp)
            .testTag(GridTestTags.HEADER),
        contentAlignment = Alignment.CenterStart,
    ) {
        Text(
            text = label,
            color = MaterialTheme.colorScheme.primary,
            fontWeight = FontWeight.SemiBold,
            fontSize = 13.sp,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

@Composable
private fun GridRowView(
    row: GridRow,
    thumbnails: Map<String, File>,
    rotationTurns: Map<String, Int>,
    onPhotoClick: (PhotoItem) -> Unit,
) {
    Column(Modifier.fillMaxWidth()) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = JustifiedLayout.H_PADDING_DP.dp)
                .height(row.heightDp.dp),
        ) {
            row.items.forEachIndexed { index, item ->
                if (index > 0) Spacer(Modifier.width(JustifiedLayout.SPACING_DP.dp))
                PhotoTile(
                    photo = item.photo,
                    thumbnail = thumbnails[item.photo.path],
                    turns = rotationTurns[item.photo.path] ?: 0,
                    onClick = { onPhotoClick(item.photo) },
                    modifier = Modifier.width(item.widthDp.dp).fillMaxHeight(),
                )
            }
        }
        Spacer(Modifier.height(JustifiedLayout.SPACING_DP.dp))
    }
}

@Composable
private fun PhotoTile(
    photo: PhotoItem,
    thumbnail: File?,
    turns: Int,
    onClick: () -> Unit,
    modifier: Modifier,
) {
    BoxWithConstraints(
        modifier = modifier
            .clip(RoundedCornerShape(4.dp))
            .background(Color(0xFF2A2A2E))
            .clickable(onClick = onClick)
            .testTag(GridTestTags.TILE),
        contentAlignment = Alignment.Center,
    ) {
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
            val quarterTurns = ViewerRotation.normalize(turns)
            if (image != null) {
                // Same rule as the viewer: swap layout bounds for odd turns.
                val imageModifier = if (quarterTurns % 2 == 1) {
                    Modifier.size(maxHeight, maxWidth)
                } else {
                    Modifier.fillMaxSize()
                }.graphicsLayer { rotationZ = 90f * quarterTurns }
                Image(
                    bitmap = image,
                    contentDescription = photo.name,
                    contentScale = ContentScale.Fit,
                    modifier = imageModifier,
                )
            }
        } else {
            Text(
                text = if (photo.isVideo) "▶" else "…",
                color = Color.White.copy(alpha = 0.54f),
                fontSize = 14.sp,
            )
        }
        if (photo.isVideo) {
            Text(
                text = "VIDEO",
                modifier = Modifier
                    .align(Alignment.BottomStart)
                    .padding(3.dp)
                    .background(Color.Black.copy(alpha = 0.65f), RoundedCornerShape(3.dp))
                    .padding(horizontal = 3.dp),
                color = Color.White,
                fontSize = 8.sp,
                fontWeight = FontWeight.SemiBold,
            )
        }
    }
}
