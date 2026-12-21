package com.photoalbum.photo_gallery.ui.duplicates

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Checkbox
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.photoalbum.photo_gallery.ui.GalleryUiState
import com.photoalbum.photo_gallery.ui.viewer.PhotoInfo

internal object DuplicatesTestTags {
    const val LIST = "duplicates-list"
    const val GROUP = "duplicate-group"
    const val ITEM = "duplicate-item"
    const val TRASH = "duplicates-trash"
    const val BACK = "duplicates-back"
    const val RESCAN = "duplicates-rescan"
    const val PROGRESS = "duplicates-progress"
    const val EMPTY = "duplicates-empty"
}

data class DuplicatesActions(
    val onBack: () -> Unit = {},
    val onRescan: () -> Unit = {},
    val onToggle: (String) -> Unit = {},
    val onTrashSelected: () -> Unit = {},
    val onClearNotice: () -> Unit = {},
)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun DuplicatesContent(
    state: GalleryUiState,
    actions: DuplicatesActions,
    modifier: Modifier = Modifier,
) {
    val snackbar = remember { SnackbarHostState() }
    LaunchedEffect(state.notice) {
        val notice = state.notice ?: return@LaunchedEffect
        snackbar.showSnackbar(notice)
        actions.onClearNotice()
    }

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
                            .testTag(DuplicatesTestTags.BACK),
                    ) { Text("←", fontSize = 20.sp, color = MaterialTheme.colorScheme.onSurface) }
                },
                title = { Text(if (state.duplicatesScanning) "Finding duplicates" else "Duplicates") },
                actions = {
                    Box(
                        modifier = Modifier.clickable(enabled = !state.duplicatesScanning, onClick = actions.onRescan)
                            .padding(horizontal = 12.dp, vertical = 10.dp)
                            .testTag(DuplicatesTestTags.RESCAN),
                    ) { Text("↻", fontSize = 18.sp, color = MaterialTheme.colorScheme.primary) }
                },
            )
        },
        snackbarHost = { SnackbarHost(snackbar) },
        bottomBar = {
            if (state.duplicateSelected.isNotEmpty()) {
                Surface(
                    color = MaterialTheme.colorScheme.surface,
                    tonalElevation = 0.dp,
                    shadowElevation = 0.dp,
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Row(
                        modifier = Modifier.fillMaxWidth().padding(8.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        TextButton(
                            onClick = actions.onTrashSelected,
                            modifier = Modifier.testTag(DuplicatesTestTags.TRASH),
                        ) {
                            Text("Move ${state.duplicateSelected.size} selected to trash")
                        }
                    }
                }
            }
        },
    ) { padding ->
        Box(Modifier.fillMaxSize().padding(padding)) {
            when {
                state.duplicatesScanning -> Column(
                    modifier = Modifier.align(Alignment.Center).testTag(DuplicatesTestTags.PROGRESS),
                    horizontalAlignment = Alignment.CenterHorizontally,
                ) {
                    CircularProgressIndicator(
                        progress = {
                            if (state.duplicatesTotal == 0) 0f
                            else state.duplicatesScanned.toFloat() / state.duplicatesTotal
                        },
                    )
                    Spacer(Modifier.fillMaxWidth().padding(4.dp))
                    Text(
                        text = if (state.duplicatesTotal == 0) {
                            "Grouping files by size…"
                        } else {
                            "Comparing ${state.duplicatesScanned} / ${state.duplicatesTotal} files…"
                        },
                        fontSize = 13.sp,
                    )
                }

                state.duplicateGroups.isEmpty() -> Column(
                    modifier = Modifier.align(Alignment.Center).testTag(DuplicatesTestTags.EMPTY),
                    horizontalAlignment = Alignment.CenterHorizontally,
                ) {
                    Text("✓", fontSize = 48.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                    Text("No duplicates found", fontSize = 15.sp)
                }

                else -> LazyColumn(
                    modifier = Modifier.fillMaxSize().testTag(DuplicatesTestTags.LIST),
                    contentPadding = androidx.compose.foundation.layout.PaddingValues(12.dp),
                ) {
                    items(state.duplicateGroups, key = { group -> group.first().path }) { group ->
                        Surface(
                            modifier = Modifier.fillMaxWidth().padding(bottom = 10.dp)
                                .testTag(DuplicatesTestTags.GROUP),
                            shape = RoundedCornerShape(16.dp),
                            color = MaterialTheme.colorScheme.surface,
                            border = BorderStroke(1.dp, MaterialTheme.colorScheme.outlineVariant),
                        ) {
                            Column(Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
                                Text(
                                    text = "${group.size} copies · ${PhotoInfo.sizeLabel(group.first().sizeBytes)}",
                                    fontWeight = FontWeight.SemiBold,
                                    fontSize = 13.sp,
                                    color = MaterialTheme.colorScheme.onSurface,
                                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp),
                                )
                                for (photo in group) {
                                    val selected = photo.path in state.duplicateSelected
                                    Row(
                                        modifier = Modifier.fillMaxWidth()
                                            .clickable { actions.onToggle(photo.path) }
                                            .padding(horizontal = 8.dp, vertical = 4.dp)
                                            .testTag(DuplicatesTestTags.ITEM),
                                        verticalAlignment = Alignment.CenterVertically,
                                    ) {
                                        Column(Modifier.weight(1f)) {
                                            Text(
                                                text = photo.name,
                                                fontSize = 13.sp,
                                                maxLines = 1,
                                                overflow = TextOverflow.Ellipsis,
                                            )
                                            Text(
                                                text = photo.album.ifEmpty { "Photos" },
                                                fontSize = 11.sp,
                                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                                                maxLines = 1,
                                                overflow = TextOverflow.Ellipsis,
                                            )
                                        }
                                        Spacer(Modifier.width(8.dp))
                                        Checkbox(checked = selected, onCheckedChange = null)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
