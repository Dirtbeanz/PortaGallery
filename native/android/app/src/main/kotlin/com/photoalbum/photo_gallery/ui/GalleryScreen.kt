package com.photoalbum.photo_gallery.ui

import android.graphics.BitmapFactory
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.border
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ColorScheme
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Shapes
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TextField
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.viewmodel.compose.viewModel
import com.photoalbum.photo_gallery.BuildConfig
import com.photoalbum.photo_gallery.data.db.TrashEntry
import com.photoalbum.photo_gallery.data.db.VirtualAlbum
import com.photoalbum.photo_gallery.data.model.PhotoItem
import com.photoalbum.photo_gallery.platform.AndroidShare
import com.photoalbum.photo_gallery.ui.duplicates.DuplicatesActions
import com.photoalbum.photo_gallery.ui.duplicates.DuplicatesContent
import com.photoalbum.photo_gallery.ui.map.MapActions
import com.photoalbum.photo_gallery.ui.map.MapContent
import com.photoalbum.photo_gallery.ui.settings.SettingsActions
import com.photoalbum.photo_gallery.ui.settings.SettingsContent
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
import com.photoalbum.photo_gallery.ui.library.Album
import com.photoalbum.photo_gallery.ui.library.AlbumBuilder
import com.photoalbum.photo_gallery.ui.library.GalleryTab
import com.photoalbum.photo_gallery.ui.viewer.PhotoInfo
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
    const val SEARCH = "search-toggle"
    const val SEARCH_FIELD = "search-field"
    const val RESCAN = "rescan"
    const val RESCAN_PROGRESS = "rescan-progress"
    const val BACK = "back"
    const val TAB_PHOTOS = "tab-photos"
    const val TAB_ALBUMS = "tab-albums"
    const val TAB_FAVORITES = "tab-favorites"
    const val TAB_TRASH = "tab-trash"
    const val ALBUM_GRID = "album-grid"
    const val ALBUM_CARD = "album-card"
    const val COLLECTION_CARD = "collection-card"
    const val NEW_COLLECTION = "new-collection"
    const val ALBUM_ACTIONS = "album-actions"
    const val COLLECTION_ACTIONS = "collection-actions"
    const val ALBUM_LAYOUT = "album-layout"
    const val SELECT = "select-mode"
    const val SELECTION_BAR = "selection-bar"
    const val SELECTION_COUNT = "selection-count"
    const val SELECTION_CANCEL = "selection-cancel"
    const val BULK_SELECT_ALL = "bulk-select-all"
    const val BULK_FAVORITE = "bulk-favorite"
    const val BULK_COLLECTION = "bulk-collection"
    const val BULK_REMOVE = "bulk-remove"
    const val BULK_ALBUM = "bulk-album"
    const val BULK_TRASH = "bulk-trash"
    const val TRASH_LIST = "trash-list"
    const val TRASH_ITEM = "trash-item"
    const val TRASH_RESTORE = "trash-restore"
    const val EMPTY_TRASH = "empty-trash"
    const val DIALOG_INPUT = "dialog-input"
    const val DIALOG_CONFIRM = "dialog-confirm"
    const val DIALOG_CANCEL = "dialog-cancel"
    const val MORE_TAB = "more-tab"
    const val DRIVE_BANNER = "drive-banner"
    const val BULK_SHARE = "bulk-share"
    const val BULK_DOWNLOAD = "bulk-download"
}

/** Callbacks the grid screen sends up. Keeps the UI testable without a ViewModel. */
data class GalleryActions(
    val onSort: (SortMode) -> Unit = {},
    val onZoom: (Int) -> Unit = {},
    val onVisiblePhotos: (List<PhotoItem>) -> Unit = {},
    val onPhotoClick: (PhotoItem) -> Unit = {},
    val onTab: (GalleryTab) -> Unit = {},
    val onSearchQuery: (String) -> Unit = {},
    val onAlbumClick: (String) -> Unit = {},
    val onCloseAlbum: () -> Unit = {},
    val onRescan: () -> Unit = {},
    val onEnterSelection: (PhotoItem) -> Unit = {},
    val onToggleSelectionMode: () -> Unit = {},
    val onToggleSelected: (PhotoItem) -> Unit = {},
    val onClearSelection: () -> Unit = {},
    val onSelectAll: () -> Unit = {},
    val onDeselectAll: () -> Unit = {},
    val onSetAlbumLayout: (String) -> Unit = {},
    val onSetCollectionLayout: (String) -> Unit = {},
    val onBulkFavorite: (Boolean) -> Unit = {},
    val onBulkAddToCollection: (Long) -> Unit = {},
    val onBulkCreateCollection: (String) -> Unit = {},
    val onBulkRemoveFromCollection: () -> Unit = {},
    val onBulkMoveToAlbum: (String) -> Unit = {},
    val onBulkDelete: () -> Unit = {},
    val onNewCollection: (String) -> Unit = {},
    val onOpenCollection: (Long, String) -> Unit = { _, _ -> },
    val onCloseCollection: () -> Unit = {},
    val onRenameCollection: (Long, String) -> Unit = { _, _ -> },
    val onDeleteCollection: (Long) -> Unit = {},
    val onRenameAlbum: (String, String) -> Unit = { _, _ -> },
    val onDissolveAlbum: (String) -> Unit = {},
    val onDeleteAlbum: (String) -> Unit = {},
    val onRestoreTrash: (TrashEntry) -> Unit = {},
    val onEmptyTrash: () -> Unit = {},
    val onImportPick: () -> Unit = {},
    val onOpenMap: () -> Unit = {},
    val onOpenDuplicates: () -> Unit = {},
    val onOpenSettings: () -> Unit = {},
    val onShareSelected: () -> Unit = {},
    val onExportSelected: () -> Unit = {},
    val onClearNotice: () -> Unit = {},
)

private data class NameDialog(
    val title: String,
    val initial: String,
    val confirmLabel: String,
    val onConfirm: (String) -> Unit,
)

private data class ConfirmDialog(
    val title: String,
    val text: String,
    val confirmLabel: String,
    val onConfirm: () -> Unit,
)

enum class ThemeMode(val key: String, val label: String) {
    System("system", "System"),
    Light("light", "Light"),
    Dark("dark", "Dark"),
    ;

    companion object {
        fun fromKey(key: String?): ThemeMode = entries.firstOrNull { it.key == key } ?: System
    }
}

enum class AccentColor(val key: String, val label: String, val swatch: Color) {
    Blue("blue", "Blue", Color(0xFF2563EB)),
    Violet("violet", "Violet", Color(0xFF7C3AED)),
    Green("green", "Green", Color(0xFF059669)),
    Amber("amber", "Amber", Color(0xFFD97706)),
    ;

    companion object {
        fun fromKey(key: String?): AccentColor = entries.firstOrNull { it.key == key } ?: Blue
    }
}

private data class AccentScheme(
    val primary: Color,
    val onPrimary: Color,
    val primaryContainer: Color,
    val onPrimaryContainer: Color,
)

private fun accentScheme(dark: Boolean, accent: AccentColor): AccentScheme =
    if (dark) {
        when (accent) {
            AccentColor.Blue -> AccentScheme(
                Color(0xFF9DB8FF), Color(0xFF0B1F44), Color(0xFF1E3255), Color(0xFFD8E3FF),
            )
            AccentColor.Violet -> AccentScheme(
                Color(0xFFC4B5FD), Color(0xFF2A1A5E), Color(0xFF3B2A6E), Color(0xFFEDE9FE),
            )
            AccentColor.Green -> AccentScheme(
                Color(0xFF6EE7A0), Color(0xFF05301C), Color(0xFF14432E), Color(0xFFD1FAE5),
            )
            AccentColor.Amber -> AccentScheme(
                Color(0xFFFCD34D), Color(0xFF3A2600), Color(0xFF4A3611), Color(0xFFFEF3C7),
            )
        }
    } else {
        when (accent) {
            AccentColor.Blue -> AccentScheme(
                Color(0xFF2563EB), Color(0xFFFFFFFF), Color(0xFFDCE8FF), Color(0xFF0C2A6B),
            )
            AccentColor.Violet -> AccentScheme(
                Color(0xFF7C3AED), Color(0xFFFFFFFF), Color(0xFFEDE9FE), Color(0xFF3B1D8F),
            )
            AccentColor.Green -> AccentScheme(
                Color(0xFF059669), Color(0xFFFFFFFF), Color(0xFFD1FAE5), Color(0xFF064E3B),
            )
            AccentColor.Amber -> AccentScheme(
                Color(0xFFD97706), Color(0xFFFFFFFF), Color(0xFFFEF3C7), Color(0xFF78350F),
            )
        }
    }

@Composable
fun galleryColorScheme(dark: Boolean, accent: AccentColor = AccentColor.Blue): ColorScheme {
    val a = accentScheme(dark, accent)
    return if (dark) {
        darkColorScheme(
            primary = a.primary,
            onPrimary = a.onPrimary,
            primaryContainer = a.primaryContainer,
            onPrimaryContainer = a.onPrimaryContainer,
            secondary = Color(0xFFB9C4D8),
            onSecondary = Color(0xFF233043),
            secondaryContainer = Color(0xFF273548),
            onSecondaryContainer = Color(0xFFDCE4F5),
            background = Color(0xFF0F1115),
            onBackground = Color(0xFFF1F3F6),
            surface = Color(0xFF16191F),
            onSurface = Color(0xFFF1F3F6),
            surfaceVariant = Color(0xFF20242C),
            onSurfaceVariant = Color(0xFF9AA3B2),
            outline = Color(0xFF343A45),
            outlineVariant = Color(0xFF272C35),
            error = Color(0xFFFFB4AB),
            onError = Color(0xFF690005),
            errorContainer = Color(0xFF5C1A1A),
            onErrorContainer = Color(0xFFFFDAD6),
        )
    } else {
        lightColorScheme(
            primary = a.primary,
            onPrimary = a.onPrimary,
            primaryContainer = a.primaryContainer,
            onPrimaryContainer = a.onPrimaryContainer,
            secondary = Color(0xFF4B5B72),
            onSecondary = Color(0xFFFFFFFF),
            secondaryContainer = Color(0xFFE6ECF5),
            onSecondaryContainer = Color(0xFF1B2738),
            background = Color(0xFFF5F6F8),
            onBackground = Color(0xFF111827),
            surface = Color(0xFFFFFFFF),
            onSurface = Color(0xFF111827),
            surfaceVariant = Color(0xFFEDF0F4),
            onSurfaceVariant = Color(0xFF6B7280),
            outline = Color(0xFFD8DDE6),
            outlineVariant = Color(0xFFE5E8EE),
            error = Color(0xFFDC2626),
            onError = Color(0xFFFFFFFF),
            errorContainer = Color(0xFFFEE2E2),
            onErrorContainer = Color(0xFF7F1D1D),
        )
    }
}

private val GalleryTypography = Typography(
    titleLarge = TextStyle(fontWeight = FontWeight.SemiBold, fontSize = 20.sp, letterSpacing = (-0.2).sp),
    titleMedium = TextStyle(fontWeight = FontWeight.SemiBold, fontSize = 16.sp),
    titleSmall = TextStyle(fontWeight = FontWeight.SemiBold, fontSize = 14.sp),
    bodyLarge = TextStyle(fontSize = 15.sp),
    bodyMedium = TextStyle(fontSize = 14.sp),
    bodySmall = TextStyle(fontSize = 12.sp),
    labelLarge = TextStyle(fontWeight = FontWeight.Medium, fontSize = 13.sp),
    labelMedium = TextStyle(fontWeight = FontWeight.Medium, fontSize = 12.sp),
    labelSmall = TextStyle(fontWeight = FontWeight.Medium, fontSize = 11.sp),
)

private val GalleryShapes = Shapes(
    extraSmall = RoundedCornerShape(6.dp),
    small = RoundedCornerShape(10.dp),
    medium = RoundedCornerShape(14.dp),
    large = RoundedCornerShape(20.dp),
    extraLarge = RoundedCornerShape(28.dp),
)

@Composable
fun PortaGalleryTheme(
    themeMode: ThemeMode = ThemeMode.System,
    accent: AccentColor = AccentColor.Blue,
    content: @Composable () -> Unit,
) {
    val dark = when (themeMode) {
        ThemeMode.System -> isSystemInDarkTheme()
        ThemeMode.Light -> false
        ThemeMode.Dark -> true
    }
    MaterialTheme(
        colorScheme = galleryColorScheme(dark, accent),
        typography = GalleryTypography,
        shapes = GalleryShapes,
        content = content,
    )
}

@Composable
fun GalleryScreen(viewModel: GalleryViewModel = viewModel()) {
    val state by viewModel.state.collectAsState()
    val thumbnails by viewModel.thumbnails.collectAsState()
    val viewer by viewModel.viewer.collectAsState()
    val context = LocalContext.current
    var screen by rememberSaveable { mutableStateOf("gallery") }
    var pendingImport by remember { mutableStateOf<List<Uri>>(emptyList()) }
    val importPicker = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenMultipleDocuments(),
    ) { uris ->
        if (uris.isNotEmpty()) pendingImport = uris
    }

    val showViewer = viewer != null && (screen == "gallery" || screen == "map")
    if (showViewer) {
        ViewerContent(
            state = state,
            viewer = viewer,
            actions = ViewerActions(
                onClose = viewModel::closeViewer,
                onPageChanged = viewModel::onViewerPageChanged,
                onToggleFavorite = viewModel::toggleFavorite,
                onRotate = viewModel::rotateCurrent,
                onDateTaken = viewModel::setDateTaken,
                onSaveNotes = viewModel::saveNotes,
                onDelete = viewModel::deleteCurrentFromViewer,
                onShare = { path -> AndroidShare.share(context, listOf(File(path))) },
                onDownload = { path -> viewModel.exportPhotos(listOf(path)) },
            ),
        )
    } else when (screen) {
        "settings" -> SettingsContent(
            state = state,
            configPath = viewModel.configFilePath,
            logPath = viewModel.logPath,
            versionLabel = "${BuildConfig.VERSION_NAME} (build ${BuildConfig.VERSION_CODE})",
            actions = SettingsActions(
                onBack = { screen = "gallery" },
                onSetLibraryPath = viewModel::setLibraryPath,
                onToggleHidden = viewModel::setShowHiddenFolders,
                onSetThemeMode = viewModel::setThemeMode,
                onSetAccentColor = viewModel::setAccentColor,
                onBackupReport = { viewModel.exportBackupReport() },
                onDismissReport = viewModel::clearBackupReport,
                onRescan = viewModel::rescan,
                onRebuildThumbnails = { viewModel.rebuildThumbnails() },
                onOpenDuplicates = {
                    screen = "duplicates"
                    viewModel.scanDuplicates()
                },
                onOpenGithub = { AndroidShare.openUrl(context, "https://github.com/Dirtbeanz/PortaGallery") },
                onCopyLog = { viewModel.copyLogToDownloads() },
                onClearNotice = viewModel::clearNotice,
            ),
        )
        "duplicates" -> DuplicatesContent(
            state = state,
            actions = DuplicatesActions(
                onBack = { screen = "gallery" },
                onRescan = viewModel::scanDuplicates,
                onToggle = viewModel::toggleDuplicateSelected,
                onTrashSelected = viewModel::trashSelectedDuplicates,
                onClearNotice = viewModel::clearNotice,
            ),
        )
        "map" -> MapContent(
            state = state,
            actions = MapActions(
                onBack = { screen = "gallery" },
                onRescan = viewModel::loadMapPoints,
                onPhotoClick = viewModel::openViewer,
                onVisiblePhotos = viewModel::onVisiblePhotos,
            ),
            thumbnails = thumbnails,
        )
        else -> GalleryContent(
            state = state,
            thumbnails = thumbnails,
            actions = GalleryActions(
                onSort = viewModel::setSort,
                onZoom = viewModel::setZoom,
                onVisiblePhotos = viewModel::onVisiblePhotos,
                onPhotoClick = viewModel::openViewer,
                onTab = viewModel::setTab,
                onSearchQuery = viewModel::setSearchQuery,
                onAlbumClick = viewModel::openAlbum,
                onCloseAlbum = viewModel::closeAlbum,
                onRescan = viewModel::rescan,
                onEnterSelection = { viewModel.enterSelection(it.path) },
                onToggleSelectionMode = viewModel::toggleSelectionMode,
                onToggleSelected = { viewModel.toggleSelected(it.path) },
                onClearSelection = viewModel::clearSelection,
                onSelectAll = viewModel::selectAll,
                onDeselectAll = viewModel::deselectAll,
                onSetAlbumLayout = viewModel::setAlbumLayout,
                onSetCollectionLayout = viewModel::setCollectionLayout,
                onBulkFavorite = viewModel::setFavoritesSelected,
                onBulkAddToCollection = viewModel::addSelectedToCollection,
                onBulkCreateCollection = viewModel::createSelectedCollection,
                onBulkRemoveFromCollection = viewModel::removeSelectedFromCollection,
                onBulkMoveToAlbum = viewModel::moveSelectedToAlbum,
                onBulkDelete = viewModel::deleteSelectedToTrash,
                onNewCollection = viewModel::createCollection,
                onOpenCollection = viewModel::openCollection,
                onCloseCollection = viewModel::closeCollection,
                onRenameCollection = viewModel::renameCollection,
                onDeleteCollection = viewModel::deleteCollection,
                onRenameAlbum = viewModel::renameAlbum,
                onDissolveAlbum = viewModel::dissolveAlbum,
                onDeleteAlbum = viewModel::deleteAlbum,
                onRestoreTrash = viewModel::restoreTrashItem,
                onEmptyTrash = viewModel::emptyTrash,
                onImportPick = { importPicker.launch(arrayOf("image/*", "video/*")) },
                onOpenMap = {
                    screen = "map"
                    viewModel.loadMapPoints()
                },
                onOpenDuplicates = {
                    screen = "duplicates"
                    viewModel.scanDuplicates()
                },
                onOpenSettings = { screen = "settings" },
                onShareSelected = {
                    AndroidShare.share(context, state.selectedPaths.map { File(it) })
                },
                onExportSelected = { viewModel.exportPhotos(state.selectedPaths.toList()) },
                onClearNotice = viewModel::clearNotice,
            ),
        )
    }

    if (pendingImport.isNotEmpty()) {
        ImportDialog(
            albums = state.albums,
            onPick = { subFolder ->
                val uris = pendingImport
                pendingImport = emptyList()
                viewModel.importUris(context.contentResolver, uris, subFolder)
            },
            onDismiss = { pendingImport = emptyList() },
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
    // Reopen the search field when the screen returns with an active query.
    var searchOpen by remember { mutableStateOf(state.searchQuery.isNotEmpty()) }
    var nameDialog by remember { mutableStateOf<NameDialog?>(null) }
    var confirmDialog by remember { mutableStateOf<ConfirmDialog?>(null) }
    var collectionChooser by remember { mutableStateOf(false) }
    var albumChooser by remember { mutableStateOf(false) }
    var moreOpen by remember { mutableStateOf(false) }
    val snackbar = remember { SnackbarHostState() }
    LaunchedEffect(state.notice) {
        val notice = state.notice ?: return@LaunchedEffect
        snackbar.showSnackbar(notice)
        actions.onClearNotice()
    }

    val albumPath = state.albumPath
    val collectionId = state.collectionId
    val collectionName = state.collectionName
    val isAlbumsRoot = state.tab == GalleryTab.ALBUMS && albumPath == null && collectionId == null
    val isDetail = albumPath != null || collectionId != null
    val hasGrid = state.tab == GalleryTab.PHOTOS || state.tab == GalleryTab.FAVORITES || isDetail
    val allFavorite = state.selectedPaths.isNotEmpty() && state.selectedPaths.all { it in state.favoritePaths }
    val allSelected = state.selectedPaths.isNotEmpty() &&
        state.sections.all { section -> section.photos.all { it.path in state.selectedPaths } }
    val albumCoverPaths = remember(state.albums) {
        state.albums.mapTo(HashSet()) { it.coverPhotoPath }
    }
    LaunchedEffect(isAlbumsRoot, albumCoverPaths, state.tab) {
        if (isAlbumsRoot) {
            actions.onVisiblePhotos(state.photos.filter { it.path in albumCoverPaths })
        }
    }

    Scaffold(
        modifier = modifier,
        containerColor = MaterialTheme.colorScheme.background,
        snackbarHost = { SnackbarHost(snackbar) },
        topBar = {
            TopAppBar(
                colors = TopAppBarDefaults.topAppBarColors(
                    containerColor = MaterialTheme.colorScheme.background,
                ),
                navigationIcon = {
                    if (isDetail) {
                        CompactAction(
                            text = "←",
                            tag = GridTestTags.BACK,
                            color = MaterialTheme.colorScheme.onSurface,
                            fontSize = 20,
                            onClick = { if (albumPath != null) actions.onCloseAlbum() else actions.onCloseCollection() },
                        )
                    }
                },
                title = {
                    when {
                        state.selectionMode -> Text(
                            text = if (state.selectedPaths.size == 1) "1 selected"
                            else "${state.selectedPaths.size} selected",
                            modifier = Modifier.testTag(GridTestTags.SELECTION_COUNT),
                        )
                        albumPath != null -> Text(AlbumBuilder.title(albumPath))
                        collectionName != null -> Text(collectionName)
                        state.tab == GalleryTab.PHOTOS && searchOpen && !state.selectionMode -> TextField(
                            value = state.searchQuery,
                            onValueChange = actions.onSearchQuery,
                            placeholder = { Text("Search photos...") },
                            singleLine = true,
                            modifier = Modifier.fillMaxWidth().testTag(GridTestTags.SEARCH_FIELD),
                        )
                        state.tab == GalleryTab.TRASH -> Text("Trash (${state.trashItems.size})")
                        else -> Text(state.tab.label)
                    }
                },
                actions = {
                    if (state.selectionMode) {
                        CompactAction(
                            text = "Cancel",
                            tag = GridTestTags.SELECTION_CANCEL,
                            fontSize = 13,
                            onClick = actions.onClearSelection,
                        )
                    } else {
                        if (state.tab == GalleryTab.PHOTOS) {
                            CompactAction(
                                text = if (searchOpen) "Close" else "Search",
                                tag = GridTestTags.SEARCH,
                                fontSize = 13,
                                onClick = {
                                    if (searchOpen) {
                                        searchOpen = false
                                        actions.onSearchQuery("")
                                    } else {
                                        searchOpen = true
                                    }
                                },
                            )
                        }
                        if (isAlbumsRoot) {
                            if (state.albums.isNotEmpty() || state.virtualAlbums.isNotEmpty()) {
                                ActionMenu(
                                    tag = GridTestTags.ALBUM_LAYOUT,
                                    text = "Layout",
                                    items = listOf(
                                        "Albums: List" to { actions.onSetAlbumLayout("list") },
                                        "Albums: Grid" to { actions.onSetAlbumLayout("grid") },
                                        "Collections: List" to { actions.onSetCollectionLayout("list") },
                                        "Collections: Grid" to { actions.onSetCollectionLayout("grid") },
                                    ),
                                )
                            }
                            CompactAction(
                                text = "New collection",
                                tag = GridTestTags.NEW_COLLECTION,
                                fontSize = 12,
                                onClick = {
                                    nameDialog = NameDialog("New collection", "", "Create") { actions.onNewCollection(it) }
                                },
                            )
                        }
                        if (albumPath != null) {
                            ActionMenu(
                                tag = GridTestTags.ALBUM_ACTIONS,
                                items = listOf(
                                    "Rename album" to {
                                        nameDialog = NameDialog("Rename album", AlbumBuilder.title(albumPath), "Rename") {
                                            actions.onRenameAlbum(albumPath, it)
                                        }
                                    },
                                    "Move contents to Photos" to {
                                        confirmDialog = ConfirmDialog(
                                            "Dissolve album?",
                                            "All files in this album move to the Photos folder.",
                                            "Move",
                                        ) { actions.onDissolveAlbum(albumPath) }
                                    },
                                    "Delete album and photos" to {
                                        confirmDialog = ConfirmDialog(
                                            "Delete album?",
                                            "All photos in this album move to the trash.",
                                            "Delete",
                                        ) { actions.onDeleteAlbum(albumPath) }
                                    },
                                ),
                            )
                        }
                        if (collectionId != null && collectionName != null) {
                            ActionMenu(
                                tag = GridTestTags.COLLECTION_ACTIONS,
                                items = listOf(
                                    "Rename collection" to {
                                        nameDialog = NameDialog("Rename collection", collectionName, "Rename") {
                                            actions.onRenameCollection(collectionId, it)
                                        }
                                    },
                                    "Delete collection" to {
                                        confirmDialog = ConfirmDialog(
                                            "Delete collection?",
                                            "Photos stay in your library.",
                                            "Delete",
                                        ) { actions.onDeleteCollection(collectionId) }
                                    },
                                ),
                            )
                        }
                        if (hasGrid && state.sections.isNotEmpty()) {
                            CompactAction(
                                text = "Select",
                                tag = GridTestTags.SELECT,
                                fontSize = 13,
                                onClick = actions.onToggleSelectionMode,
                            )
                        }
                        if (hasGrid) {
                            SortMenu(state.sortMode, actions.onSort)
                        }
                        if (state.tab == GalleryTab.TRASH && state.trashItems.isNotEmpty()) {
                            CompactAction(
                                text = "Empty",
                                tag = GridTestTags.EMPTY_TRASH,
                                color = MaterialTheme.colorScheme.error,
                                fontSize = 13,
                                onClick = {
                                    confirmDialog = ConfirmDialog(
                                        "Empty trash?",
                                        "This permanently deletes ${state.trashItems.size} item(s). This cannot be undone.",
                                        "Delete permanently",
                                    ) { actions.onEmptyTrash() }
                                },
                            )
                        }
                        if (state.tab != GalleryTab.TRASH) {
                            CompactAction(
                                text = "↻",
                                tag = GridTestTags.RESCAN,
                                fontSize = 18,
                                onClick = actions.onRescan,
                            )
                        }
                    }
                },
            )
        },
        bottomBar = {
            if (state.selectionMode) {
                SelectionBar(
                    state = state,
                    allFavorite = allFavorite,
                    allSelected = allSelected,
                    onSelectAll = actions.onSelectAll,
                    onDeselectAll = actions.onDeselectAll,
                    onFavorite = { actions.onBulkFavorite(!allFavorite) },
                    onCollection = { collectionChooser = true },
                    onRemove = actions.onBulkRemoveFromCollection,
                    onAlbum = { albumChooser = true },
                    onShare = actions.onShareSelected,
                    onDownload = actions.onExportSelected,
                    onTrash = {
                        confirmDialog = ConfirmDialog(
                            "Move to trash?",
                            "${state.selectedPaths.size} photo(s) move to the trash. You can restore them later.",
                            "Move to trash",
                        ) { actions.onBulkDelete() }
                    },
                )
            } else if (!isDetail) {
                NavigationBar(
                    containerColor = MaterialTheme.colorScheme.surface,
                    tonalElevation = 0.dp,
                ) {
                    for (tab in GalleryTab.values()) {
                        NavigationBarItem(
                            selected = state.tab == tab,
                            onClick = { actions.onTab(tab) },
                            icon = { Text(tab.glyph, fontSize = 18.sp) },
                            label = { Text(tab.label, fontSize = 11.sp) },
                            modifier = Modifier.testTag(
                                when (tab) {
                                    GalleryTab.PHOTOS -> GridTestTags.TAB_PHOTOS
                                    GalleryTab.ALBUMS -> GridTestTags.TAB_ALBUMS
                                    GalleryTab.FAVORITES -> GridTestTags.TAB_FAVORITES
                                    GalleryTab.TRASH -> GridTestTags.TAB_TRASH
                                },
                            ),
                        )
                    }
                    NavigationBarItem(
                        selected = false,
                        onClick = { moreOpen = true },
                        icon = { Text("⋯", fontSize = 18.sp) },
                        label = { Text("More", fontSize = 11.sp) },
                        modifier = Modifier.testTag(GridTestTags.MORE_TAB),
                    )
                }
            }
        },
    ) { padding ->
        Column(Modifier.fillMaxSize().padding(padding)) {
            if (state.driveMissing) {
                Surface(
                    color = MaterialTheme.colorScheme.errorContainer,
                    modifier = Modifier.fillMaxWidth()
                        .testTag(GridTestTags.DRIVE_BANNER)
                        .clickable(onClick = actions.onRescan),
                ) {
                    Text(
                        text = "Storage drive not connected or access not granted. Tap to retry.",
                        color = MaterialTheme.colorScheme.onErrorContainer,
                        fontSize = 12.sp,
                        modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp),
                    )
                }
            }
            if (state.isRescanning) {
                LinearProgressIndicator(
                    modifier = Modifier.fillMaxWidth().testTag(GridTestTags.RESCAN_PROGRESS),
                )
            }
            Box(Modifier.fillMaxSize()) {
                when {
                    state.tab == GalleryTab.TRASH -> TrashList(state.trashItems, actions.onRestoreTrash)
                    isAlbumsRoot -> AlbumsAndCollections(
                        albums = state.albums,
                        collections = state.virtualAlbums,
                        albumLayout = state.albumLayout,
                        collectionLayout = state.collectionLayout,
                        thumbnails = thumbnails,
                        onAlbumClick = actions.onAlbumClick,
                        onCollectionClick = actions.onOpenCollection,
                    )
                    state.sections.isEmpty() -> EmptyState(state)
                    else -> key(
                        state.tab,
                        state.albumPath,
                        state.collectionId,
                        state.searchQuery,
                        state.sortMode,
                    ) { GalleryGrid(state, thumbnails, actions) }
                }
            }
        }
    }

    nameDialog?.let { dialog ->
        var text by remember(dialog) { mutableStateOf(dialog.initial) }
        AlertDialog(
            onDismissRequest = { nameDialog = null },
            title = { Text(dialog.title) },
            text = {
                OutlinedTextField(
                    value = text,
                    onValueChange = { text = it },
                    singleLine = true,
                    modifier = Modifier.testTag(GridTestTags.DIALOG_INPUT),
                )
            },
            confirmButton = {
                TextButton(
                    onClick = {
                        nameDialog = null
                        dialog.onConfirm(text)
                    },
                    modifier = Modifier.testTag(GridTestTags.DIALOG_CONFIRM),
                ) { Text(dialog.confirmLabel) }
            },
            dismissButton = {
                TextButton(
                    onClick = { nameDialog = null },
                    modifier = Modifier.testTag(GridTestTags.DIALOG_CANCEL),
                ) { Text("Cancel") }
            },
        )
    }

    confirmDialog?.let { dialog ->
        AlertDialog(
            onDismissRequest = { confirmDialog = null },
            title = { Text(dialog.title) },
            text = { Text(dialog.text) },
            confirmButton = {
                TextButton(
                    onClick = {
                        confirmDialog = null
                        dialog.onConfirm()
                    },
                    modifier = Modifier.testTag(GridTestTags.DIALOG_CONFIRM),
                ) { Text(dialog.confirmLabel) }
            },
            dismissButton = {
                TextButton(
                    onClick = { confirmDialog = null },
                    modifier = Modifier.testTag(GridTestTags.DIALOG_CANCEL),
                ) { Text("Cancel") }
            },
        )
    }

    if (collectionChooser) {
        AlertDialog(
            onDismissRequest = { collectionChooser = false },
            title = { Text("Add to collection") },
            text = {
                Column {
                    for (collection in state.virtualAlbums) {
                        TextButton(
                            onClick = {
                                collectionChooser = false
                                actions.onBulkAddToCollection(collection.id)
                            },
                        ) { Text("${collection.name} (${collection.count})") }
                    }
                    TextButton(
                        onClick = {
                            collectionChooser = false
                            nameDialog = NameDialog("New collection", "", "Create") {
                                actions.onBulkCreateCollection(it)
                            }
                        },
                    ) { Text("New collection…") }
                }
            },
            confirmButton = {},
            dismissButton = {
                TextButton(
                    onClick = { collectionChooser = false },
                    modifier = Modifier.testTag(GridTestTags.DIALOG_CANCEL),
                ) { Text("Cancel") }
            },
        )
    }

    if (albumChooser) {
        AlertDialog(
            onDismissRequest = { albumChooser = false },
            title = { Text("Move to album") },
            text = {
                Column {
                    for (album in state.albums) {
                        TextButton(
                            onClick = {
                                albumChooser = false
                                actions.onBulkMoveToAlbum(album.path)
                            },
                        ) { Text(if (album.path.isEmpty()) "Photos" else album.path) }
                    }
                }
            },
            confirmButton = {},
            dismissButton = {
                TextButton(
                    onClick = { albumChooser = false },
                    modifier = Modifier.testTag(GridTestTags.DIALOG_CANCEL),
                ) { Text("Cancel") }
            },
        )
    }

    if (moreOpen) {
        AlertDialog(
            onDismissRequest = { moreOpen = false },
            title = { Text("More") },
            text = {
                Column {
                    TextButton(onClick = {
                        moreOpen = false
                        actions.onImportPick()
                    }) { Text("Import photos") }
                    TextButton(onClick = {
                        moreOpen = false
                        actions.onOpenMap()
                    }) { Text("Map") }
                    TextButton(onClick = {
                        moreOpen = false
                        actions.onOpenDuplicates()
                    }) { Text("Find duplicates") }
                    TextButton(onClick = {
                        moreOpen = false
                        actions.onOpenSettings()
                    }) { Text("Settings") }
                }
            },
            confirmButton = {},
            dismissButton = {
                TextButton(
                    onClick = { moreOpen = false },
                    modifier = Modifier.testTag(GridTestTags.DIALOG_CANCEL),
                ) { Text("Close") }
            },
        )
    }
}

@Composable
private fun CompactAction(
    text: String,
    tag: String,
    onClick: () -> Unit,
    color: Color = MaterialTheme.colorScheme.primary,
    fontSize: Int = 13,
) {
    Box(
        modifier = Modifier
            .clip(RoundedCornerShape(50))
            .clickable(onClick = onClick)
            .padding(horizontal = 10.dp, vertical = 7.dp)
            .testTag(tag),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            text = text,
            color = color,
            fontSize = fontSize.sp,
            fontWeight = FontWeight.Medium,
            maxLines = 1,
        )
    }
}

@Composable
private fun ActionMenu(tag: String, items: List<Pair<String, () -> Unit>>, text: String = "⋮") {
    var open by remember { mutableStateOf(false) }
    Box {
        CompactAction(text = text, tag = tag, fontSize = if (text == "⋮") 18 else 13, onClick = { open = true })
        DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
            for ((label, action) in items) {
                DropdownMenuItem(
                    text = { Text(label) },
                    onClick = {
                        open = false
                        action()
                    },
                )
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun SelectionBar(
    state: GalleryUiState,
    allFavorite: Boolean,
    allSelected: Boolean,
    onSelectAll: () -> Unit,
    onDeselectAll: () -> Unit,
    onFavorite: () -> Unit,
    onCollection: () -> Unit,
    onRemove: () -> Unit,
    onAlbum: () -> Unit,
    onShare: () -> Unit,
    onDownload: () -> Unit,
    onTrash: () -> Unit,
) {
    val hasSelection = state.selectedPaths.isNotEmpty()
    Surface(
        modifier = Modifier.fillMaxWidth().testTag(GridTestTags.SELECTION_BAR),
        color = MaterialTheme.colorScheme.surface,
        tonalElevation = 0.dp,
        shadowElevation = 0.dp,
    ) {
        FlowRow(
            modifier = Modifier.fillMaxWidth().padding(horizontal = 4.dp, vertical = 4.dp),
            verticalArrangement = Arrangement.Center,
        ) {
            TextButton(
                onClick = { if (allSelected) onDeselectAll() else onSelectAll() },
                modifier = Modifier.testTag(GridTestTags.BULK_SELECT_ALL),
            ) {
                Text(if (allSelected) "Deselect all" else "Select all", fontSize = 12.sp)
            }
            if (state.collectionId != null) {
                TextButton(
                    enabled = hasSelection,
                    onClick = onRemove,
                    modifier = Modifier.testTag(GridTestTags.BULK_REMOVE),
                ) {
                    Text("Remove", fontSize = 12.sp)
                }
            }
            TextButton(
                enabled = hasSelection,
                onClick = onFavorite,
                modifier = Modifier.testTag(GridTestTags.BULK_FAVORITE),
            ) {
                Text(if (allFavorite) "♥" else "♡", fontSize = 18.sp)
            }
            TextButton(
                enabled = hasSelection,
                onClick = onCollection,
                modifier = Modifier.testTag(GridTestTags.BULK_COLLECTION),
            ) {
                Text("Collection", fontSize = 12.sp)
            }
            TextButton(
                enabled = hasSelection,
                onClick = onAlbum,
                modifier = Modifier.testTag(GridTestTags.BULK_ALBUM),
            ) {
                Text("Album", fontSize = 12.sp)
            }
            TextButton(
                enabled = hasSelection,
                onClick = onShare,
                modifier = Modifier.testTag(GridTestTags.BULK_SHARE),
            ) {
                Text("Share", fontSize = 12.sp)
            }
            TextButton(
                enabled = hasSelection,
                onClick = onDownload,
                modifier = Modifier.testTag(GridTestTags.BULK_DOWNLOAD),
            ) {
                Text("Save", fontSize = 12.sp)
            }
            TextButton(
                enabled = hasSelection,
                onClick = onTrash,
                modifier = Modifier.testTag(GridTestTags.BULK_TRASH),
            ) {
                Text("Trash", fontSize = 12.sp)
            }
        }
    }
}

@Composable
private fun EmptyState(state: GalleryUiState) {
    val text = when {
        state.collectionId != null -> "This collection is empty"
        state.tab == GalleryTab.ALBUMS -> "This album is empty"
        state.tab == GalleryTab.FAVORITES -> "No favorites yet"
        state.searchQuery.isNotBlank() -> "No photos match your search"
        state.isLoading -> "Loading…"
        else -> "No photos here yet"
    }
    Column(
        modifier = Modifier.fillMaxSize().padding(24.dp).testTag(GridTestTags.EMPTY),
        verticalArrangement = Arrangement.Center,
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Text(
            text = text,
            fontWeight = FontWeight.SemiBold,
            fontSize = 16.sp,
            color = MaterialTheme.colorScheme.onSurface,
        )
        if (state.tab == GalleryTab.FAVORITES) {
            Spacer(Modifier.height(6.dp))
            Text(
                text = "Tap the heart icon on any photo to add it here.",
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                fontSize = 13.sp,
            )
        }
    }
}

@Composable
private fun SortMenu(sortMode: SortMode, onSort: (SortMode) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        CompactAction(text = sortMode.label, tag = GridTestTags.SORT, onClick = { open = true })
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
private fun SectionLabel(text: String) {
    Text(
        text = text,
        modifier = Modifier.padding(horizontal = 4.dp, vertical = 6.dp),
        fontWeight = FontWeight.SemiBold,
        fontSize = 12.sp,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )
}

private fun albumCountLabel(count: Int): String = when (count) {
    0 -> "Empty"
    1 -> "1 photo"
    else -> "$count photos"
}

@Composable
private fun AlbumsAndCollections(
    albums: List<Album>,
    collections: List<VirtualAlbum>,
    albumLayout: String,
    collectionLayout: String,
    thumbnails: Map<String, File>,
    onAlbumClick: (String) -> Unit,
    onCollectionClick: (Long, String) -> Unit,
) {
    if (albums.isEmpty() && collections.isEmpty()) {
        Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
            Text("No albums found", modifier = Modifier.testTag(GridTestTags.EMPTY))
        }
        return
    }
    BoxWithConstraints(Modifier.fillMaxSize().testTag(GridTestTags.ALBUM_GRID)) {
        val columns = (maxWidth.value / 150f).toInt().coerceAtLeast(2)
        LazyColumn(
            modifier = Modifier.fillMaxSize(),
            contentPadding = PaddingValues(12.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            if (collections.isNotEmpty()) {
                item(key = "header-collections") { SectionLabel("Collections") }
                if (collectionLayout == "list") {
                    items(collections, key = { "c:${it.id}" }) { collection ->
                        CollectionRow(collection, onClick = { onCollectionClick(collection.id, collection.name) })
                    }
                } else {
                    items(collections.chunked(columns), key = { "cr:${it.first().id}" }) { row ->
                        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                            for (collection in row) {
                                CollectionCard(
                                    collection = collection,
                                    modifier = Modifier.weight(1f),
                                    onClick = { onCollectionClick(collection.id, collection.name) },
                                )
                            }
                            repeat(columns - row.size) { Spacer(Modifier.weight(1f)) }
                        }
                    }
                }
            }
            if (albums.isNotEmpty()) {
                item(key = "header-albums") { SectionLabel("Folders") }
                if (albumLayout == "list") {
                    items(albums, key = { "a:${it.path}" }) { album ->
                        AlbumRow(album, thumbnails[album.coverPhotoPath], onClick = { onAlbumClick(album.path) })
                    }
                } else {
                    items(albums.chunked(columns), key = { "ar:${it.first().path}" }) { row ->
                        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                            for (album in row) {
                                AlbumCard(
                                    album = album,
                                    coverThumbnail = thumbnails[album.coverPhotoPath],
                                    modifier = Modifier.weight(1f),
                                    onClick = { onAlbumClick(album.path) },
                                )
                            }
                            repeat(columns - row.size) { Spacer(Modifier.weight(1f)) }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun AlbumCover(album: Album, coverThumbnail: File?, modifier: Modifier = Modifier) {
    Box(
        modifier = modifier.background(MaterialTheme.colorScheme.surfaceVariant),
        contentAlignment = Alignment.Center,
    ) {
        if (coverThumbnail != null) {
            val bitmap by produceState<ImageBitmap?>(initialValue = null, coverThumbnail.path) {
                value = withContext(Dispatchers.IO) {
                    try {
                        BitmapFactory.decodeFile(coverThumbnail.path)?.asImageBitmap()
                    } catch (_: Exception) {
                        null
                    }
                }
            }
            val image = bitmap
            if (image != null) {
                Image(
                    bitmap = image,
                    contentDescription = album.name,
                    contentScale = ContentScale.Crop,
                    modifier = Modifier.fillMaxSize(),
                )
            } else {
                Text(
                    text = "▤",
                    color = MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.6f),
                    fontSize = 24.sp,
                )
            }
        } else {
            Text(
                text = "▤",
                color = MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.6f),
                fontSize = 24.sp,
            )
        }
    }
}

@Composable
private fun CollectionRow(collection: VirtualAlbum, onClick: () -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(12.dp))
            .background(MaterialTheme.colorScheme.secondaryContainer)
            .clickable(onClick = onClick)
            .padding(10.dp)
            .testTag(GridTestTags.COLLECTION_CARD),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(
            modifier = Modifier.size(48.dp).clip(RoundedCornerShape(10.dp))
                .background(MaterialTheme.colorScheme.surface.copy(alpha = 0.5f)),
            contentAlignment = Alignment.Center,
        ) {
            Text("▣", color = MaterialTheme.colorScheme.onSecondaryContainer, fontSize = 22.sp)
        }
        Spacer(Modifier.width(10.dp))
        Text(
            text = collection.name,
            modifier = Modifier.weight(1f),
            color = MaterialTheme.colorScheme.onSecondaryContainer,
            fontWeight = FontWeight.SemiBold,
            fontSize = 14.sp,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
        Text(
            text = "${collection.count}",
            color = MaterialTheme.colorScheme.onSecondaryContainer.copy(alpha = 0.7f),
            fontSize = 12.sp,
        )
    }
}

@Composable
private fun AlbumRow(album: Album, coverThumbnail: File?, onClick: () -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(12.dp))
            .background(MaterialTheme.colorScheme.surface)
            .border(1.dp, MaterialTheme.colorScheme.outlineVariant, RoundedCornerShape(12.dp))
            .clickable(onClick = onClick)
            .padding(8.dp)
            .testTag(GridTestTags.ALBUM_CARD),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        AlbumCover(album, coverThumbnail, Modifier.size(56.dp).clip(RoundedCornerShape(8.dp)))
        Spacer(Modifier.width(10.dp))
        Column(Modifier.weight(1f)) {
            Text(
                text = AlbumBuilder.title(album.path),
                fontWeight = FontWeight.SemiBold,
                fontSize = 14.sp,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                text = albumCountLabel(album.photoCount),
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                fontSize = 11.sp,
            )
        }
    }
}

@Composable
private fun CollectionCard(
    collection: VirtualAlbum,
    modifier: Modifier = Modifier,
    onClick: () -> Unit,
) {
    Box(
        modifier = modifier
            .aspectRatio(1.4f)
            .clip(RoundedCornerShape(12.dp))
            .background(MaterialTheme.colorScheme.secondaryContainer)
            .clickable(onClick = onClick)
            .testTag(GridTestTags.COLLECTION_CARD),
    ) {
        Text(
            text = "▣",
            modifier = Modifier.align(Alignment.TopEnd).padding(8.dp),
            color = MaterialTheme.colorScheme.onSecondaryContainer,
            fontSize = 18.sp,
        )
        Row(
            modifier = Modifier.align(Alignment.BottomStart).fillMaxWidth().padding(8.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                text = collection.name,
                modifier = Modifier.weight(1f),
                color = MaterialTheme.colorScheme.onSecondaryContainer,
                fontWeight = FontWeight.SemiBold,
                fontSize = 13.sp,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                text = "${collection.count}",
                color = MaterialTheme.colorScheme.onSecondaryContainer.copy(alpha = 0.7f),
                fontSize = 12.sp,
            )
        }
    }
}

@Composable
private fun AlbumCard(
    album: Album,
    coverThumbnail: File?,
    modifier: Modifier = Modifier,
    onClick: () -> Unit,
) {
    Box(
        modifier = modifier
            .aspectRatio(0.85f)
            .clip(RoundedCornerShape(14.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant)
            .border(1.dp, MaterialTheme.colorScheme.outlineVariant, RoundedCornerShape(14.dp))
            .clickable(onClick = onClick)
            .testTag(GridTestTags.ALBUM_CARD),
    ) {
        AlbumCover(album, coverThumbnail, Modifier.fillMaxSize())
        Column(
            modifier = Modifier.align(Alignment.BottomStart).fillMaxWidth()
                .background(Color(0x99000000)).padding(8.dp),
        ) {
            Text(
                text = AlbumBuilder.title(album.path),
                color = Color.White,
                fontWeight = FontWeight.SemiBold,
                fontSize = 13.sp,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                text = albumCountLabel(album.photoCount),
                color = Color.White.copy(alpha = 0.7f),
                fontSize = 11.sp,
            )
        }
    }
}

@Composable
private fun TrashList(items: List<TrashEntry>, onRestore: (TrashEntry) -> Unit) {
    if (items.isEmpty()) {
        Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
            Text("Trash is empty", modifier = Modifier.testTag(GridTestTags.EMPTY))
        }
        return
    }
    LazyColumn(Modifier.fillMaxSize().testTag(GridTestTags.TRASH_LIST)) {
        items(items, key = { it.trashedPath }) { item ->
            Row(
                modifier = Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 8.dp)
                    .testTag(GridTestTags.TRASH_ITEM),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Column(Modifier.weight(1f)) {
                    Text(
                        text = File(item.originalPath).name,
                        fontWeight = FontWeight.Medium,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Text(
                        text = "Deleted ${PhotoInfo.formatDateTime(item.deletedAtMs)}",
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        fontSize = 11.sp,
                    )
                }
                TextButton(
                    onClick = { onRestore(item) },
                    modifier = Modifier.testTag(GridTestTags.TRASH_RESTORE),
                ) { Text("Restore") }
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
        val anchorRef = remember { arrayOfNulls<ZoomAnchor>(1) }
        val restoringRef = remember { booleanArrayOf(false) }
        val previousLayoutRef = remember { arrayOfNulls<GridLayout>(1) }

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
        LaunchedEffect(visiblePhotos, state.thumbnailVersion) {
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

        fun currentScrollDp(): Float {
            val info = listState.layoutInfo
            val item = info.visibleItemsInfo.firstOrNull() ?: return 0f
            if (item.index !in layout.entries.indices) return 0f
            return layout.entries[item.index].startDp +
                (item.offset - info.viewportStartOffset) / density.density
        }

        LaunchedEffect(layout, state.sections) {
            val previous = previousLayoutRef[0]
            previousLayoutRef[0] = layout
            val explicit = pendingAnchor
            pendingAnchor = null
            val anchor = explicit ?: if (previous != null && previous !== layout) anchorRef[0] else null
            if (anchor != null) {
                val target = GridAnchor.restoreTarget(layout, state.sections, anchor)
                if (target != null) {
                    restoringRef[0] = true
                    try {
                        listState.scrollToItem(
                            target.entryIndex,
                            (target.offsetDp * density.density).roundToInt(),
                        )
                    } finally {
                        restoringRef[0] = false
                        anchorRef[0] = GridAnchor.capture(layout, state.sections, currentScrollDp())
                    }
                }
            }
        }

        LaunchedEffect(listState, layout, state.sections) {
            snapshotFlow { currentScrollDp() }.collect { offset ->
                if (!restoringRef[0]) {
                    anchorRef[0] = GridAnchor.capture(layout, state.sections, offset)
                }
            }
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
                        GridRowView(
                            row = row,
                            thumbnails = thumbnails,
                            rotationTurns = state.rotationTurns,
                            selectedPaths = state.selectedPaths,
                            onPhotoClick = { photo ->
                                if (state.selectionMode) actions.onToggleSelected(photo) else actions.onPhotoClick(photo)
                            },
                            onPhotoLongClick = actions.onEnterSelection,
                        )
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
            color = MaterialTheme.colorScheme.onSurface,
            fontWeight = FontWeight.SemiBold,
            fontSize = 14.sp,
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
    selectedPaths: Set<String>,
    onPhotoClick: (PhotoItem) -> Unit,
    onPhotoLongClick: (PhotoItem) -> Unit,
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
                    selected = item.photo.path in selectedPaths,
                    onClick = { onPhotoClick(item.photo) },
                    onLongClick = { onPhotoLongClick(item.photo) },
                    modifier = Modifier.width(item.widthDp.dp).fillMaxHeight(),
                )
            }
        }
        Spacer(Modifier.height(JustifiedLayout.SPACING_DP.dp))
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun PhotoTile(
    photo: PhotoItem,
    thumbnail: File?,
    turns: Int,
    selected: Boolean,
    onClick: () -> Unit,
    onLongClick: () -> Unit,
    modifier: Modifier,
) {
    val shape = RoundedCornerShape(12.dp)
    BoxWithConstraints(
        modifier = modifier
            .clip(shape)
            .background(MaterialTheme.colorScheme.surfaceVariant)
            .then(
                if (selected) {
                    Modifier.border(2.dp, MaterialTheme.colorScheme.primary, shape)
                } else {
                    Modifier
                },
            )
            .combinedClickable(onClick = onClick, onLongClick = onLongClick)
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
                color = MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.7f),
                fontSize = 14.sp,
            )
        }
        if (photo.isVideo) {
            Text(
                text = "VIDEO",
                modifier = Modifier
                    .align(Alignment.BottomStart)
                    .padding(6.dp)
                    .background(Color.Black.copy(alpha = 0.7f), RoundedCornerShape(5.dp))
                    .padding(horizontal = 5.dp, vertical = 2.dp),
                color = Color.White,
                fontSize = 8.sp,
                fontWeight = FontWeight.SemiBold,
            )
        }
        if (selected) {
            Box(
                modifier = Modifier
                    .align(Alignment.TopEnd)
                    .padding(6.dp)
                    .size(20.dp)
                    .background(MaterialTheme.colorScheme.primary, RoundedCornerShape(50)),
                contentAlignment = Alignment.Center,
            ) {
                Text(
                    text = "✓",
                    color = MaterialTheme.colorScheme.onPrimary,
                    fontSize = 12.sp,
                    fontWeight = FontWeight.Bold,
                )
            }
        }
    }
}
