package com.photoalbum.photo_gallery.ui.viewer

import android.graphics.BitmapFactory
import android.util.LruCache
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.detectTransformGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.pager.HorizontalPager
import androidx.compose.foundation.pager.rememberPagerState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DatePicker
import androidx.compose.material3.DatePickerDialog
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberDatePickerState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.photoalbum.photo_gallery.data.metadata.ExifTags
import com.photoalbum.photo_gallery.data.metadata.PhotoMetadata
import com.photoalbum.photo_gallery.data.model.PhotoItem
import com.photoalbum.photo_gallery.platform.VideoPlayerView
import com.photoalbum.photo_gallery.ui.GalleryUiState
import com.photoalbum.photo_gallery.ui.ViewerUiState
import java.io.File
import java.time.ZoneId
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

internal object ViewerTestTags {
    const val PAGE = "viewer-page"
    const val PHOTO_NAME = "viewer-photo-name"
    const val CLOSE = "viewer-close"
    const val FAVORITE = "viewer-favorite"
    const val ROTATE_LEFT = "viewer-rotate-left"
    const val ROTATE_RIGHT = "viewer-rotate-right"
    const val INFO = "viewer-info"
    const val DELETE = "viewer-delete"
    const val INFO_PANEL = "viewer-info-panel"
    const val SHARE = "viewer-share"
    const val DOWNLOAD = "viewer-download"
    const val VIDEO = "viewer-video"
    const val EDIT_NOTES = "viewer-edit-notes"
    const val NOTES_TAGS = "viewer-notes-tags"
    const val NOTES_COMMENT = "viewer-notes-comment"
    const val NOTES_SAVE = "viewer-notes-save"
    const val NOTES_CANCEL = "viewer-notes-cancel"
    const val EDIT_DATE = "viewer-edit-date"
    const val CLEAR_DATE = "viewer-clear-date"
    const val DATE_CONFIRM = "viewer-date-confirm"
    const val DATE_CANCEL = "viewer-date-cancel"
    const val CONFIRM_DELETE = "viewer-confirm-delete"
    const val CANCEL_DELETE = "viewer-cancel-delete"
}

data class ViewerActions(
    val onClose: () -> Unit = {},
    val onPageChanged: (Int) -> Unit = {},
    val onToggleFavorite: (String) -> Unit = {},
    val onRotate: (Int) -> Unit = {},
    val onDateTaken: (Long?) -> Unit = {},
    val onSaveNotes: (String, List<String>, String) -> Unit = { _, _, _ -> },
    val onShare: (String) -> Unit = {},
    val onDownload: (String) -> Unit = {},
    val onDelete: () -> Unit = {},
)

/** Decodes viewer images off the main thread and keeps a small LRU cache. */
internal object ViewerImageLoader {
    private const val MAX_SIDE = 2048
    private val cache = LruCache<String, ImageBitmap>(4)

    fun cached(path: String): ImageBitmap? = cache.get(path)

    suspend fun load(path: String): ImageBitmap? {
        cache.get(path)?.let { return it }
        val decoded = withContext(Dispatchers.IO) { decode(path) } ?: return null
        cache.put(path, decoded)
        return decoded
    }

    suspend fun preload(photos: List<PhotoItem>, index: Int) {
        for (i in NeighborPlanner.preloadTargets(index, photos.size)) {
            val path = photos[i].path
            if (cache.get(path) == null) load(path)
        }
    }

    private fun decode(path: String): ImageBitmap? {
        return try {
            val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
            BitmapFactory.decodeFile(path, bounds)
            val longest = maxOf(bounds.outWidth, bounds.outHeight)
            if (longest <= 0) return null
            var sample = 1
            while (longest / (sample * 2) >= MAX_SIDE) sample *= 2
            val options = BitmapFactory.Options().apply { inSampleSize = sample }
            BitmapFactory.decodeFile(path, options)?.asImageBitmap()
        } catch (_: Exception) {
            null
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun ViewerContent(
    state: GalleryUiState,
    viewer: ViewerUiState?,
    actions: ViewerActions,
) {
    if (viewer == null || viewer.photos.isEmpty()) return
    val photos = viewer.photos
    val index = viewer.index.coerceIn(0, photos.lastIndex)
    val current = photos[index]
    val favorite = current.path in state.favoritePaths
    val dateOverride = current.path in state.dateOverrides

    var infoVisible by remember { mutableStateOf(false) }
    var confirmDelete by remember { mutableStateOf(false) }
    var showDatePicker by remember { mutableStateOf(false) }
    var notesEditorOpen by remember { mutableStateOf(false) }
    var zoom by remember(current.path) { mutableStateOf(ViewerZoom.reset()) }

    val metadata: PhotoMetadata? by produceState<PhotoMetadata?>(initialValue = null, current.path) {
        value = withContext(Dispatchers.IO) { ExifTags.read(File(current.path)) }
    }

    val latestIndex by rememberUpdatedState(index)
    val pagerState = rememberPagerState(initialPage = index, pageCount = { photos.size })
    LaunchedEffect(pagerState) {
        snapshotFlow { pagerState.settledPage }.collect { page ->
            if (page != latestIndex) actions.onPageChanged(page)
        }
    }
    LaunchedEffect(index, photos.size) {
        if (index in 0 until pagerState.pageCount && pagerState.settledPage != index) {
            pagerState.scrollToPage(index)
        }
    }
    LaunchedEffect(current.path, photos.size) {
        ViewerImageLoader.preload(photos, index)
    }

    Box(Modifier.fillMaxSize().background(Color.Black)) {
        HorizontalPager(
            state = pagerState,
            userScrollEnabled = !ViewerZoom.isZoomed(zoom),
            modifier = Modifier.fillMaxSize().testTag(ViewerTestTags.PAGE),
        ) { page ->
            val photo = photos[page]
            ViewerPage(
                photo = photo,
                turns = state.rotationTurns[photo.path] ?: 0,
                zoom = if (page == index) zoom else ViewerZoom.reset(),
                onZoom = { zoom = it },
            )
        }

        Row(
            modifier = Modifier.align(Alignment.TopCenter).fillMaxWidth().padding(4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            TextButton(onClick = actions.onClose, modifier = Modifier.testTag(ViewerTestTags.CLOSE)) {
                Text("Close", color = Color.White, fontSize = 13.sp)
            }
            Text(
                text = current.name,
                modifier = Modifier.weight(1f).testTag(ViewerTestTags.PHOTO_NAME),
                color = Color.White,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                fontSize = 13.sp,
            )
            TextButton(
                onClick = { actions.onToggleFavorite(current.path) },
                modifier = Modifier.testTag(ViewerTestTags.FAVORITE),
                contentPadding = PaddingValues(horizontal = 6.dp),
            ) {
                Text(if (favorite) "♥" else "♡", color = Color.White, fontSize = 18.sp)
            }
            TextButton(
                onClick = { actions.onRotate(-1) },
                modifier = Modifier.testTag(ViewerTestTags.ROTATE_LEFT),
                contentPadding = PaddingValues(horizontal = 6.dp),
            ) {
                Text("↺", color = Color.White, fontSize = 18.sp)
            }
            TextButton(
                onClick = { actions.onRotate(1) },
                modifier = Modifier.testTag(ViewerTestTags.ROTATE_RIGHT),
                contentPadding = PaddingValues(horizontal = 6.dp),
            ) {
                Text("↻", color = Color.White, fontSize = 18.sp)
            }
            TextButton(
                onClick = { infoVisible = !infoVisible },
                modifier = Modifier.testTag(ViewerTestTags.INFO),
                contentPadding = PaddingValues(horizontal = 6.dp),
            ) {
                Text("i", color = Color.White, fontWeight = FontWeight.Bold, fontSize = 16.sp)
            }
            TextButton(
                onClick = { confirmDelete = true },
                modifier = Modifier.testTag(ViewerTestTags.DELETE),
                contentPadding = PaddingValues(horizontal = 6.dp),
            ) {
                Text("Trash", color = Color.White, fontSize = 12.sp)
            }
        }

        Row(
            modifier = Modifier.align(Alignment.BottomEnd).padding(8.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            TextButton(
                onClick = { actions.onDownload(current.path) },
                modifier = Modifier.testTag(ViewerTestTags.DOWNLOAD),
                contentPadding = PaddingValues(horizontal = 8.dp),
            ) {
                Text("⇩ Save", color = Color.White, fontSize = 12.sp)
            }
            TextButton(
                onClick = { actions.onShare(current.path) },
                modifier = Modifier.testTag(ViewerTestTags.SHARE),
                contentPadding = PaddingValues(horizontal = 8.dp),
            ) {
                Text("Share", color = Color.White, fontSize = 12.sp)
            }
        }

        if (infoVisible) {
            Surface(
                modifier = Modifier.align(Alignment.BottomCenter).fillMaxWidth()
                    .testTag(ViewerTestTags.INFO_PANEL),
                color = Color(0xE6212124),
            ) {
                Column(
                    Modifier
                        .fillMaxWidth()
                        .heightIn(max = 340.dp)
                        .verticalScroll(rememberScrollState())
                        .padding(12.dp),
                ) {
                    for (row in PhotoInfo.rows(current, favorite, metadata, state.notes[current.path])) {
                        if (row.label == "Date taken") {
                            Row(
                                modifier = Modifier.padding(vertical = 2.dp),
                                verticalAlignment = Alignment.CenterVertically,
                            ) {
                                InfoLabel("Date taken")
                                Text(
                                    text = row.value,
                                    modifier = Modifier.weight(1f),
                                    color = Color.White,
                                    fontSize = 12.sp,
                                )
                                if (dateOverride) {
                                    TextButton(
                                        onClick = { actions.onDateTaken(null) },
                                        modifier = Modifier.testTag(ViewerTestTags.CLEAR_DATE),
                                        contentPadding = PaddingValues(horizontal = 6.dp),
                                    ) { Text("Clear", color = Color(0xFFB0B0B0), fontSize = 11.sp) }
                                }
                                TextButton(
                                    onClick = { showDatePicker = true },
                                    modifier = Modifier.testTag(ViewerTestTags.EDIT_DATE),
                                    contentPadding = PaddingValues(horizontal = 6.dp),
                                ) { Text("Edit", color = Color(0xFFB0B0B0), fontSize = 11.sp) }
                            }
                        } else {
                            Row(Modifier.padding(vertical = 2.dp)) {
                                InfoLabel(row.label)
                                Text(
                                    text = row.value,
                                    modifier = Modifier.weight(1f),
                                    color = Color.White,
                                    fontSize = 12.sp,
                                )
                            }
                        }
                    }
                    Row(Modifier.padding(vertical = 2.dp), verticalAlignment = Alignment.CenterVertically) {
                        InfoLabel("Tags & comment")
                        Spacer(Modifier.weight(1f))
                        TextButton(
                            onClick = { notesEditorOpen = true },
                            modifier = Modifier.testTag(ViewerTestTags.EDIT_NOTES),
                            contentPadding = PaddingValues(horizontal = 6.dp),
                        ) { Text("Edit", color = Color(0xFFB0B0B0), fontSize = 11.sp) }
                    }
                }
            }
        }

        if (notesEditorOpen) {
            var tagsText by remember { mutableStateOf(state.notes[current.path]?.tags?.joinToString(", ") ?: "") }
            var commentText by remember { mutableStateOf(state.notes[current.path]?.comment ?: "") }
            AlertDialog(
                onDismissRequest = { notesEditorOpen = false },
                title = { Text("Tags & comment") },
                text = {
                    Column {
                        OutlinedTextField(
                            value = tagsText,
                            onValueChange = { tagsText = it },
                            label = { Text("Tags") },
                            placeholder = { Text("beach, family, 2024...") },
                            singleLine = true,
                            modifier = Modifier.testTag(ViewerTestTags.NOTES_TAGS),
                        )
                        Spacer(Modifier.height(8.dp))
                        OutlinedTextField(
                            value = commentText,
                            onValueChange = { commentText = it },
                            label = { Text("Comment") },
                            modifier = Modifier.testTag(ViewerTestTags.NOTES_COMMENT),
                        )
                    }
                },
                confirmButton = {
                    TextButton(
                        onClick = {
                            actions.onSaveNotes(current.path, NotesEdit.parseTags(tagsText), commentText)
                            notesEditorOpen = false
                        },
                        modifier = Modifier.testTag(ViewerTestTags.NOTES_SAVE),
                    ) { Text("Save") }
                },
                dismissButton = {
                    TextButton(
                        onClick = { notesEditorOpen = false },
                        modifier = Modifier.testTag(ViewerTestTags.NOTES_CANCEL),
                    ) { Text("Cancel") }
                },
            )
        }

        if (showDatePicker) {
            val initialDate = current.dateTakenMs
                ?: metadata?.dateTaken
                    ?.atZone(ZoneId.systemDefault())?.toInstant()?.toEpochMilli()
                ?: System.currentTimeMillis()
            val pickerState = rememberDatePickerState(
                initialSelectedDateMillis = DateEdit.toPickerMillis(initialDate),
            )
            DatePickerDialog(
                onDismissRequest = { showDatePicker = false },
                confirmButton = {
                    TextButton(
                        onClick = {
                            pickerState.selectedDateMillis?.let {
                                actions.onDateTaken(DateEdit.fromPickerMillis(it))
                            }
                            showDatePicker = false
                        },
                        modifier = Modifier.testTag(ViewerTestTags.DATE_CONFIRM),
                    ) { Text("OK") }
                },
                dismissButton = {
                    TextButton(
                        onClick = { showDatePicker = false },
                        modifier = Modifier.testTag(ViewerTestTags.DATE_CANCEL),
                    ) { Text("Cancel") }
                },
            ) {
                DatePicker(state = pickerState)
            }
        }

        if (confirmDelete) {
            AlertDialog(
                onDismissRequest = { confirmDelete = false },
                title = { Text("Move to trash?") },
                text = { Text("The file moves to the .trash folder in your library.") },
                confirmButton = {
                    TextButton(
                        onClick = {
                            confirmDelete = false
                            actions.onDelete()
                        },
                        modifier = Modifier.testTag(ViewerTestTags.CONFIRM_DELETE),
                    ) { Text("Move to trash") }
                },
                dismissButton = {
                    TextButton(
                        onClick = { confirmDelete = false },
                        modifier = Modifier.testTag(ViewerTestTags.CANCEL_DELETE),
                    ) { Text("Cancel") }
                },
            )
        }
    }
}

@Composable
private fun InfoLabel(text: String) {
    Text(
        text = text,
        modifier = Modifier.width(90.dp),
        color = Color(0xFFB0B0B0),
        fontSize = 12.sp,
    )
}

@Composable
private fun ViewerPage(
    photo: PhotoItem,
    turns: Int,
    zoom: ZoomState,
    onZoom: (ZoomState) -> Unit,
) {
    val latestZoom by rememberUpdatedState(zoom)
    val latestOnZoom by rememberUpdatedState(onZoom)

    if (photo.isVideo) {
        Box(Modifier.fillMaxSize().testTag(ViewerTestTags.VIDEO), contentAlignment = Alignment.Center) {
            VideoPlayerView(path = photo.path, modifier = Modifier.fillMaxSize())
        }
        return
    }

    BoxWithConstraints(
        modifier = Modifier.fillMaxSize().pointerInput(photo.path) {
            detectTransformGestures { _, pan, zoomChange, _ ->
                latestOnZoom(
                    ViewerZoom.transform(
                        latestZoom,
                        zoomChange,
                        pan.x,
                        pan.y,
                        size.width.toFloat(),
                        size.height.toFloat(),
                    ),
                )
            }
        },
        contentAlignment = Alignment.Center,
    ) {
        val bitmap by produceState<ImageBitmap?>(
            initialValue = ViewerImageLoader.cached(photo.path),
            photo.path,
        ) {
            value = ViewerImageLoader.load(photo.path)
        }
        val image = bitmap
        val quarterTurns = ViewerRotation.normalize(turns)
        if (image != null) {
            // Layout in swapped bounds for odd turns so the rotated image fits.
            val swapped = quarterTurns % 2 == 1
            val width = if (swapped) maxHeight else maxWidth
            val height = if (swapped) maxWidth else maxHeight
            Image(
                bitmap = image,
                contentDescription = photo.name,
                contentScale = ContentScale.Fit,
                modifier = Modifier.size(width, height).graphicsLayer {
                    scaleX = zoom.scale
                    scaleY = zoom.scale
                    translationX = zoom.offsetX
                    translationY = zoom.offsetY
                    rotationZ = 90f * quarterTurns
                },
            )
        } else {
            Text(
                text = if (photo.isVideo) "▶" else photo.name,
                color = Color.White.copy(alpha = 0.7f),
            )
        }
    }
}
