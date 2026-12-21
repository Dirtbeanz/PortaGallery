package com.photoalbum.photo_gallery.ui.settings

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.photoalbum.photo_gallery.ui.AccentColor
import com.photoalbum.photo_gallery.ui.GalleryUiState
import com.photoalbum.photo_gallery.ui.ThemeMode
import com.photoalbum.photo_gallery.ui.viewer.PhotoInfo
import java.io.File

internal object SettingsTestTags {
    const val LIST = "settings-list"
    const val BACK = "settings-back"
    const val LIBRARY_PATH = "settings-library-path"
    const val CHANGE_PATH = "settings-change-path"
    const val PATH_INPUT = "settings-path-input"
    const val HIDDEN = "settings-hidden"
    const val REPORT = "settings-report"
    const val RESCAN = "settings-rescan"
    const val REBUILD = "settings-rebuild"
    const val DUPLICATES = "settings-duplicates"
    const val CONFIG = "settings-config"
    const val LOG = "settings-log"
    const val COPY_LOG = "settings-copy-log"
    const val GITHUB = "settings-github"
    const val VERSION = "settings-version"
    const val DIALOG_CONFIRM = "settings-dialog-confirm"
    const val DIALOG_CANCEL = "settings-dialog-cancel"
    const val REPORT_CLOSE = "settings-report-close"
    const val REPORT_TEXT = "settings-report-text"
}

data class SettingsActions(
    val onBack: () -> Unit = {},
    val onSetLibraryPath: (String) -> Boolean = { false },
    val onToggleHidden: (Boolean) -> Unit = {},
    val onSetThemeMode: (ThemeMode) -> Unit = {},
    val onSetAccentColor: (AccentColor) -> Unit = {},
    val onBackupReport: () -> Unit = {},
    val onDismissReport: () -> Unit = {},
    val onRescan: () -> Unit = {},
    val onRebuildThumbnails: () -> Unit = {},
    val onOpenDuplicates: () -> Unit = {},
    val onOpenGithub: () -> Unit = {},
    val onCopyLog: () -> Unit = {},
    val onClearNotice: () -> Unit = {},
)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun SettingsContent(
    state: GalleryUiState,
    configPath: String,
    logPath: String?,
    versionLabel: String,
    actions: SettingsActions,
    modifier: Modifier = Modifier,
) {
    val snackbar = remember { SnackbarHostState() }
    var pathDialog by remember { mutableStateOf(false) }
    var confirmRebuild by remember { mutableStateOf(false) }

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
                            .testTag(SettingsTestTags.BACK),
                    ) { Text("←", fontSize = 20.sp, color = MaterialTheme.colorScheme.onSurface) }
                },
                title = { Text("Settings", fontWeight = FontWeight.SemiBold) },
            )
        },
        snackbarHost = { SnackbarHost(snackbar) },
    ) { padding ->
        Column(
            modifier = Modifier.fillMaxSize().padding(padding)
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 16.dp, vertical = 8.dp)
                .testTag(SettingsTestTags.LIST),
        ) {
            Section("Library") {
                SettingRow(
                    tag = SettingsTestTags.LIBRARY_PATH,
                    title = "Photo library",
                    subtitle = state.libraryPath ?: "Not set",
                ) {
                    pathDialog = true
                }
                Text(
                    text = "Tap to change the library folder path.",
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    fontSize = 11.sp,
                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 4.dp),
                )
            }
            Section("Appearance") {
                Text(
                    text = "Theme",
                    fontWeight = FontWeight.Medium,
                    fontSize = 14.sp,
                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 6.dp),
                )
                Row(
                    modifier = Modifier.fillMaxWidth()
                        .padding(start = 12.dp, end = 12.dp, bottom = 8.dp),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    for (mode in ThemeMode.entries) {
                        SelectChip(
                            label = mode.label,
                            selected = state.themeMode == mode,
                            tag = "settings-theme-${mode.key}",
                            onClick = { actions.onSetThemeMode(mode) },
                        )
                    }
                }
                Text(
                    text = "Accent color",
                    fontWeight = FontWeight.Medium,
                    fontSize = 14.sp,
                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 6.dp),
                )
                Row(
                    modifier = Modifier.fillMaxWidth()
                        .padding(start = 12.dp, end = 12.dp, bottom = 8.dp),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    for (accent in AccentColor.entries) {
                        SelectChip(
                            label = accent.label,
                            selected = state.accentColor == accent,
                            tag = "settings-accent-${accent.key}",
                            swatch = accent.swatch,
                            onClick = { actions.onSetAccentColor(accent) },
                        )
                    }
                }
            }
            Section("Storage") {
                val videos = state.photos.count { it.isVideo }
                val images = state.photos.size - videos
                SettingRow(tag = "settings-stat-photos", title = "Photos", value = images.toString())
                SettingRow(tag = "settings-stat-videos", title = "Videos", value = videos.toString())
                SettingRow(tag = "settings-stat-albums", title = "Albums", value = state.albums.size.toString())
                SettingRow(tag = "settings-stat-favorites", title = "Favorites", value = state.favoritePaths.size.toString())
                SettingRow(tag = "settings-stat-trash", title = "Trash", value = state.trashItems.size.toString())
            }
            Section("Library options") {
                Row(
                    modifier = Modifier.fillMaxWidth()
                        .clickable { actions.onToggleHidden(!state.showHiddenFolders) }
                        .padding(horizontal = 12.dp, vertical = 6.dp)
                        .testTag(SettingsTestTags.HIDDEN),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Column(Modifier.weight(1f)) {
                        Text("Show hidden folders", fontWeight = FontWeight.Medium, fontSize = 14.sp)
                        Text(
                            "Include folders marked with .nomedia",
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            fontSize = 11.sp,
                        )
                    }
                    Switch(checked = state.showHiddenFolders, onCheckedChange = null)
                }
                SettingRow(
                    tag = SettingsTestTags.REPORT,
                    title = "Backup report",
                    subtitle = "Export a CSV report of the library",
                    onClick = actions.onBackupReport,
                )
            }
            Section("Actions") {
                SettingRow(SettingsTestTags.RESCAN, "Rescan library", onClick = actions.onRescan)
                SettingRow(
                    tag = SettingsTestTags.REBUILD,
                    title = "Rebuild thumbnails",
                    subtitle = "Delete cached previews and regenerate them",
                ) { confirmRebuild = true }
                SettingRow(
                    tag = SettingsTestTags.DUPLICATES,
                    title = "Find duplicates",
                    subtitle = "Compare photos by size and content",
                    onClick = actions.onOpenDuplicates,
                )
            }
            Section("Diagnostics") {
                SettingRow(
                    tag = SettingsTestTags.CONFIG,
                    title = "Config file location",
                    subtitle = configPath,
                )
                SettingRow(
                    tag = SettingsTestTags.LOG,
                    title = "Diagnostic log",
                    subtitle = logPath ?: "No log written yet for this session.",
                )
                if (logPath != null) {
                    SettingRow(
                        tag = SettingsTestTags.COPY_LOG,
                        title = "Copy diagnostic log to Downloads",
                        onClick = actions.onCopyLog,
                    )
                }
            }
            Section("About") {
                SettingRow(SettingsTestTags.VERSION, "Version", subtitle = versionLabel)
                SettingRow(
                    tag = SettingsTestTags.GITHUB,
                    title = "GitHub repository",
                    subtitle = "github.com/Dirtbeanz/PortaGallery",
                    onClick = actions.onOpenGithub,
                )
            }
        }
    }

    if (pathDialog) {
        var text by remember { mutableStateOf(state.libraryPath.orEmpty()) }
        var error by remember { mutableStateOf<String?>(null) }
        AlertDialog(
            onDismissRequest = { pathDialog = false },
            title = { Text("Photo library path") },
            text = {
                Column {
                    OutlinedTextField(
                        value = text,
                        onValueChange = { text = it },
                        singleLine = true,
                        label = { Text("Folder path") },
                        modifier = Modifier.testTag(SettingsTestTags.PATH_INPUT),
                    )
                    error?.let {
                        Text(it, color = MaterialTheme.colorScheme.error, fontSize = 12.sp)
                    }
                }
            },
            confirmButton = {
                TextButton(
                    onClick = {
                        val clean = text.trim()
                        if (clean.isNotEmpty() && File(clean).isDirectory && actions.onSetLibraryPath(clean)) {
                            pathDialog = false
                        } else {
                            error = "Folder does not exist"
                        }
                    },
                    modifier = Modifier.testTag(SettingsTestTags.DIALOG_CONFIRM),
                ) { Text("Save") }
            },
            dismissButton = {
                TextButton(
                    onClick = { pathDialog = false },
                    modifier = Modifier.testTag(SettingsTestTags.DIALOG_CANCEL),
                ) { Text("Cancel") }
            },
        )
    }

    if (confirmRebuild) {
        AlertDialog(
            onDismissRequest = { confirmRebuild = false },
            title = { Text("Rebuild thumbnails?") },
            text = { Text("All cached previews are deleted and regenerated with the current version.") },
            confirmButton = {
                TextButton(
                    onClick = {
                        confirmRebuild = false
                        actions.onRebuildThumbnails()
                    },
                    modifier = Modifier.testTag(SettingsTestTags.DIALOG_CONFIRM),
                ) { Text("Rebuild") }
            },
            dismissButton = {
                TextButton(
                    onClick = { confirmRebuild = false },
                    modifier = Modifier.testTag(SettingsTestTags.DIALOG_CANCEL),
                ) { Text("Cancel") }
            },
        )
    }

    state.backupReport?.let { report ->
        val summary = report.summary
        val albumText = summary.albums.take(12).joinToString("\n") { "${it.first}: ${it.second}" }
        AlertDialog(
            onDismissRequest = actions.onDismissReport,
            title = { Text("Backup report") },
            text = {
                Column {
                    Text(
                        text = "Total items: ${summary.total}\n" +
                            "Photos: ${summary.photos}   Videos: ${summary.videos}\n" +
                            "Total size: ${PhotoInfo.sizeLabel(summary.totalBytes)}\n" +
                            "Albums:\n$albumText\n" +
                            "CSV saved to:\n${report.path}",
                        fontSize = 13.sp,
                        modifier = Modifier.testTag(SettingsTestTags.REPORT_TEXT),
                    )
                }
            },
            confirmButton = {
                TextButton(
                    onClick = actions.onDismissReport,
                    modifier = Modifier.testTag(SettingsTestTags.REPORT_CLOSE),
                ) { Text("Close") }
            },
        )
    }
}

@Composable
private fun SelectChip(
    label: String,
    selected: Boolean,
    tag: String,
    swatch: Color? = null,
    onClick: () -> Unit,
) {
    val shape = RoundedCornerShape(50)
    Row(
        modifier = Modifier
            .clip(shape)
            .background(
                if (selected) MaterialTheme.colorScheme.primaryContainer
                else MaterialTheme.colorScheme.surface,
            )
            .border(
                1.dp,
                if (selected) MaterialTheme.colorScheme.primary
                else MaterialTheme.colorScheme.outlineVariant,
                shape,
            )
            .clickable(onClick = onClick)
            .padding(horizontal = 10.dp, vertical = 6.dp)
            .testTag(tag),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (swatch != null) {
            Box(Modifier.size(10.dp).clip(CircleShape).background(swatch))
            Spacer(Modifier.width(5.dp))
        }
        Text(
            text = label,
            fontSize = 12.sp,
            fontWeight = FontWeight.Medium,
            color = if (selected) MaterialTheme.colorScheme.onPrimaryContainer
            else MaterialTheme.colorScheme.onSurface,
        )
    }
}

@Composable
private fun Section(title: String, content: @Composable () -> Unit) {
    Text(
        text = title,
        fontWeight = FontWeight.SemiBold,
        fontSize = 12.sp,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        modifier = Modifier.padding(start = 4.dp, top = 16.dp, bottom = 6.dp),
    )
    Surface(
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(16.dp),
        color = MaterialTheme.colorScheme.surface,
        border = BorderStroke(1.dp, MaterialTheme.colorScheme.outlineVariant),
    ) {
        Column(Modifier.padding(vertical = 4.dp)) { content() }
    }
}

@Composable
private fun SettingRow(
    tag: String,
    title: String,
    subtitle: String? = null,
    value: String? = null,
    onClick: (() -> Unit)? = null,
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .let { if (onClick != null) it.clickable(onClick = onClick) else it }
            .padding(horizontal = 12.dp, vertical = 8.dp)
            .testTag(tag),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(Modifier.weight(1f)) {
            Text(title, fontSize = 14.sp, fontWeight = FontWeight.Medium)
            if (subtitle != null) {
                Text(
                    text = subtitle,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    fontSize = 11.sp,
                )
            }
        }
        if (value != null) {
            Spacer(Modifier.width(8.dp))
            Text(value, fontSize = 13.sp)
        }
    }
}
