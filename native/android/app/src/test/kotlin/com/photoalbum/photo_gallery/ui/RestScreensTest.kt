package com.photoalbum.photo_gallery.ui

import androidx.compose.runtime.mutableStateOf
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onAllNodesWithTag
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.graphics.luminance
import com.photoalbum.photo_gallery.data.model.PhotoItem
import com.photoalbum.photo_gallery.data.report.BackupReport
import com.photoalbum.photo_gallery.ui.duplicates.DuplicatesActions
import com.photoalbum.photo_gallery.ui.duplicates.DuplicatesContent
import com.photoalbum.photo_gallery.ui.duplicates.DuplicatesTestTags
import com.photoalbum.photo_gallery.ui.library.Album
import com.photoalbum.photo_gallery.ui.map.GeoCoord
import com.photoalbum.photo_gallery.ui.map.MapActions
import com.photoalbum.photo_gallery.ui.map.MapContent
import com.photoalbum.photo_gallery.ui.map.MapTestTags
import com.photoalbum.photo_gallery.ui.settings.SettingsActions
import com.photoalbum.photo_gallery.ui.settings.SettingsContent
import com.photoalbum.photo_gallery.ui.settings.SettingsTestTags
import java.io.File
import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
@GraphicsMode(GraphicsMode.Mode.NATIVE)
class RestScreensTest {
    @get:Rule
    val compose = createComposeRule()

    private fun photo(
        name: String,
        album: String = "",
        size: Long = 100,
        video: Boolean = false,
    ) = PhotoItem(
        path = "/lib/${album.ifEmpty { "" }}/$name",
        name = name,
        album = album,
        sizeBytes = size,
        modifiedAtMs = 1_700_000_000_000L,
        isVideo = video,
    )

    @Test
    fun settingsShowsStatsAndSendsActions() {
        val tempDir = Files.createTempDirectory("settings-test").toFile()
        val s = GalleryUiState(
            isLoading = false,
            configured = true,
            photos = listOf(photo("a.jpg", "2024"), photo("b.jpg", "2024"), photo("clip.mp4", "2024", video = true)),
            albums = listOf(Album("2024", "2024", "/lib/2024/a.jpg", 3)),
            favoritePaths = setOf("/lib/2024/a.jpg"),
            trashItems = emptyList(),
            libraryPath = tempDir.path,
        )
        val calls = mutableListOf<String>()
        var savedPath: String? = null
        val ui = mutableStateOf(s)
        compose.setContent {
            PortaGalleryTheme {
                SettingsContent(
                    state = ui.value,
                    configPath = "/data/config.json",
                    logPath = "/data/logs/portagallery.log",
                    versionLabel = "2.0.0 (build 1)",
                    actions = SettingsActions(
                        onBack = { calls.add("back") },
                        onSetLibraryPath = { savedPath = it; true },
                        onToggleHidden = { calls.add("hidden:$it") },
                        onBackupReport = { calls.add("report") },
                        onDismissReport = { calls.add("dismiss-report") },
                        onRescan = { calls.add("rescan") },
                        onRebuildThumbnails = { calls.add("rebuild") },
                        onOpenDuplicates = { calls.add("duplicates") },
                        onCopyLog = { calls.add("copy-log") },
                    ),
                )
            }
        }
        compose.onNodeWithText("Photos").assertIsDisplayed()
        compose.onNodeWithTag(SettingsTestTags.HIDDEN).performScrollTo().performClick()
        assertTrue(calls.contains("hidden:true"))

        compose.onNodeWithTag(SettingsTestTags.REBUILD).performScrollTo().performClick()
        compose.onNodeWithText("Rebuild thumbnails?").assertIsDisplayed()
        compose.onNodeWithTag(SettingsTestTags.DIALOG_CONFIRM).performClick()
        assertTrue(calls.contains("rebuild"))

        compose.onNodeWithTag(SettingsTestTags.REPORT).performScrollTo().performClick()
        assertTrue(calls.contains("report"))

        compose.onNodeWithTag(SettingsTestTags.DUPLICATES).performScrollTo().performClick()
        assertTrue(calls.contains("duplicates"))
        compose.onNodeWithTag(SettingsTestTags.COPY_LOG).performScrollTo().performClick()
        assertTrue(calls.contains("copy-log"))

        // Path dialog saves an existing folder.
        compose.onNodeWithTag(SettingsTestTags.LIBRARY_PATH).performScrollTo().performClick()
        compose.onNodeWithTag(SettingsTestTags.PATH_INPUT).performTextReplacement(tempDir.path)
        compose.onNodeWithTag(SettingsTestTags.DIALOG_CONFIRM).performClick()
        assertEquals(tempDir.path, savedPath)

        // Missing folder shows an error and does not call the callback.
        compose.onNodeWithTag(SettingsTestTags.LIBRARY_PATH).performScrollTo().performClick()
        compose.onNodeWithTag(SettingsTestTags.PATH_INPUT).performTextReplacement("/no/such/folder")
        compose.onNodeWithTag(SettingsTestTags.DIALOG_CONFIRM).performClick()
        compose.onNodeWithText("Folder does not exist").assertIsDisplayed()
        compose.onNodeWithTag(SettingsTestTags.DIALOG_CANCEL).performClick()

        // Backup report dialog shows the summary.
        val report = BackupReportState("/downloads/report.csv", BackupReport.summary(ui.value.photos))
        compose.runOnIdle { ui.value = ui.value.copy(backupReport = report) }
        compose.waitForIdle()
        compose.onNodeWithTag(SettingsTestTags.REPORT_TEXT).assertIsDisplayed()
        compose.onNodeWithTag(SettingsTestTags.REPORT_CLOSE).performClick()
        assertTrue(calls.contains("dismiss-report"))
        tempDir.deleteRecursively()
    }

    @Test
    fun duplicatesScanProgressGroupsAndTrash() {
        val p1 = photo("a.jpg", "2024")
        val p2 = photo("a_copy.jpg", "2024")
        val ui = mutableStateOf(
            GalleryUiState(
                isLoading = false,
                configured = true,
                photos = listOf(p1, p2),
                duplicatesScanning = true,
                duplicatesScanned = 1,
                duplicatesTotal = 2,
            ),
        )
        val toggled = mutableListOf<String>()
        var trashed = 0
        compose.setContent {
            PortaGalleryTheme {
                DuplicatesContent(
                    state = ui.value,
                    actions = DuplicatesActions(
                        onToggle = { toggled.add(it) },
                        onTrashSelected = { trashed++ },
                    ),
                )
            }
        }
        compose.onNodeWithTag(DuplicatesTestTags.PROGRESS).assertIsDisplayed()
        compose.onNodeWithText("Comparing 1 / 2 files…").assertIsDisplayed()

        compose.runOnIdle {
            ui.value = ui.value.copy(
                duplicatesScanning = false,
                duplicateGroups = listOf(listOf(p1, p2)),
                duplicateSelected = setOf(p2.path),
            )
        }
        compose.waitForIdle()
        compose.onNodeWithTag(DuplicatesTestTags.LIST).assertIsDisplayed()
        compose.onNodeWithText("2 copies · 100 B").assertIsDisplayed()
        assertEquals(2, compose.onAllNodesWithTag(DuplicatesTestTags.ITEM).fetchSemanticsNodes().size)
        compose.onAllNodesWithTag(DuplicatesTestTags.ITEM)[0].performClick()
        assertEquals(listOf(p1.path), toggled)

        compose.onNodeWithTag(DuplicatesTestTags.TRASH).performClick()
        assertEquals(1, trashed)

        compose.runOnIdle {
            ui.value = ui.value.copy(duplicateGroups = emptyList(), duplicateSelected = emptySet())
        }
        compose.waitForIdle()
        compose.onNodeWithTag(DuplicatesTestTags.EMPTY).assertIsDisplayed()
        compose.onNodeWithTag(DuplicatesTestTags.TRASH).assertDoesNotExist()
    }

    @Test
    fun mapShowsMarkersAndOpensPhoto() {
        val p1 = photo("a.jpg", "2024")
        val p2 = photo("b.jpg", "2024")
        val ui = mutableStateOf(
            GalleryUiState(
                isLoading = false,
                configured = true,
                photos = listOf(p1, p2),
                mapPoints = listOf(MapPhoto(p1, 48.8566, 2.3522), MapPhoto(p2, 51.5074, -0.1278)),
            ),
        )
        val clicked = mutableListOf<PhotoItem>()
        compose.setContent {
            PortaGalleryTheme {
                MapContent(
                    state = ui.value,
                    actions = MapActions(onPhotoClick = { clicked.add(it) }),
                    tileLoader = { _, _, _ -> null },
                )
            }
        }
        compose.waitForIdle()
        compose.onNodeWithTag(MapTestTags.MAP).assertIsDisplayed()
        val markers = compose.onAllNodesWithTag(MapTestTags.MARKER)
        assertEquals(2, markers.fetchSemanticsNodes().size)
        markers[0].performClick()
        assertEquals(listOf(p1), clicked)

        compose.runOnIdle { ui.value = ui.value.copy(mapPoints = emptyList()) }
        compose.waitForIdle()
        compose.onNodeWithTag(MapTestTags.EMPTY).assertIsDisplayed()

        compose.runOnIdle { ui.value = ui.value.copy(mapScanning = true, mapPoints = listOf(MapPhoto(p1, 1.0, 1.0))) }
        compose.waitForIdle()
        compose.onNodeWithTag(MapTestTags.PROGRESS).assertIsDisplayed()
    }

    @Test
    fun mapGroupsNearbyPhotosIntoOneThumbnailMarkerAndRequestsLeaders() {
        val p1 = photo("a.jpg", "2024")
        val p2 = photo("b.jpg", "2024")
        val ui = mutableStateOf(
            GalleryUiState(
                isLoading = false,
                configured = true,
                photos = listOf(p1, p2),
                mapPoints = listOf(
                    MapPhoto(p1, 48.8566, 2.3522),
                    MapPhoto(p2, 48.8567, 2.3523),
                ),
            ),
        )
        val clicked = mutableListOf<PhotoItem>()
        val requested = mutableListOf<List<PhotoItem>>()
        compose.setContent {
            PortaGalleryTheme {
                MapContent(
                    state = ui.value,
                    actions = MapActions(
                        onPhotoClick = { clicked.add(it) },
                        onVisiblePhotos = { requested.add(it) },
                    ),
                    tileLoader = { _, _, _ -> null },
                )
            }
        }
        compose.waitForIdle()
        compose.onNodeWithTag(MapTestTags.MAP).assertIsDisplayed()
        assertEquals(1, compose.onAllNodesWithTag(MapTestTags.MARKER).fetchSemanticsNodes().size)
        compose.onAllNodesWithTag(MapTestTags.MARKER)[0].performClick()
        // A cluster tap zooms in instead of opening a photo.
        assertTrue(clicked.isEmpty())
        assertTrue(requested.isNotEmpty())
        assertEquals(listOf(p1.path), requested.last().map { it.path })
    }

    @Test
    fun mapProjectionScreenCoordinatesForFirstMarker() {
        val width = 320.0
        val height = 480.0
        val center = GeoCoord(48.8566, 2.3522)
        val screen = com.photoalbum.photo_gallery.ui.map.MapProjection.toScreen(
            48.8566, 2.3522, center, 6.0, width, height,
        )
        assertEquals(width / 2, screen.x, 1e-6)
        assertEquals(height / 2, screen.y, 1e-6)
    }

    @Test
    fun importDialogPicksRootAlbumAndNewAlbum() {
        val picks = mutableListOf<String?>()
        val ui = mutableStateOf(false)
        compose.setContent {
            PortaGalleryTheme {
                ImportDialog(
                    albums = listOf(Album("2024", "2024", "/lib/2024/a.jpg", 1), Album("Photos", "", "", 0)),
                    onPick = { picks.add(it) },
                    onDismiss = { ui.value = true },
                )
            }
        }
        compose.onNodeWithTag(ImportTestTags.ROOT).performClick()
        compose.onNodeWithTag(ImportTestTags.ALBUM).performClick()
        assertEquals(listOf(null, "2024"), picks)
    }

    @Test
    fun importDialogCreatesNewAlbumFolder() {
        val picks = mutableListOf<String?>()
        compose.setContent {
            PortaGalleryTheme {
                ImportDialog(
                    albums = listOf(Album("2024", "2024", "/lib/2024/a.jpg", 1)),
                    onPick = { picks.add(it) },
                    onDismiss = {},
                )
            }
        }
        compose.onNodeWithTag(ImportTestTags.NEW).performClick()
        compose.onNodeWithTag(ImportTestTags.INPUT).performTextReplacement("Trip")
        compose.onNodeWithTag(ImportTestTags.CONFIRM).performClick()
        assertEquals(listOf("Trip"), picks)
    }

    @Test
    fun themeProvidesLightAndDarkSchemes() {
        var lightLuminance = 1f
        var darkLuminance = 1f
        var lightPrimary = androidx.compose.ui.graphics.Color.Unspecified
        var darkPrimary = androidx.compose.ui.graphics.Color.Unspecified
        compose.setContent {
            val light = galleryColorScheme(false)
            val dark = galleryColorScheme(true)
            lightLuminance = light.background.luminance()
            darkLuminance = dark.background.luminance()
            lightPrimary = light.primary
            darkPrimary = dark.primary
        }
        compose.waitForIdle()
        assertTrue(lightLuminance > darkLuminance)
        assertNotEquals(lightPrimary, darkPrimary)
        assertFalse(lightPrimary == androidx.compose.ui.graphics.Color.Unspecified)
    }
}
