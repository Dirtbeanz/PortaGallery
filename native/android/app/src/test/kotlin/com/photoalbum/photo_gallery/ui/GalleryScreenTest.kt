package com.photoalbum.photo_gallery.ui

import android.graphics.Bitmap
import android.graphics.Color
import androidx.compose.runtime.mutableStateOf
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.longClick
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.performTouchInput
import androidx.compose.ui.test.onAllNodesWithContentDescription
import androidx.compose.ui.test.onAllNodesWithTag
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onFirst
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollToIndex
import androidx.compose.ui.test.performTextInput
import com.photoalbum.photo_gallery.data.db.TrashEntry
import com.photoalbum.photo_gallery.data.db.VirtualAlbum
import com.photoalbum.photo_gallery.data.model.PhotoItem
import com.photoalbum.photo_gallery.ui.grid.DateSection
import com.photoalbum.photo_gallery.ui.grid.SortField
import com.photoalbum.photo_gallery.ui.grid.SortMode
import com.photoalbum.photo_gallery.ui.grid.SortOrder
import com.photoalbum.photo_gallery.ui.grid.ZoomLevels
import com.photoalbum.photo_gallery.ui.library.Album
import com.photoalbum.photo_gallery.ui.library.GalleryTab
import java.io.File
import java.io.FileOutputStream
import kotlin.math.min
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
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
class GalleryScreenTest {
    @get:Rule
    val compose = createComposeRule()

    private fun photo(
        name: String,
        ratio: Double = 1.0,
        video: Boolean = false,
        path: String = "/fixture/$name",
    ) = PhotoItem(
        path = path,
        name = name,
        album = "",
        sizeBytes = 100,
        modifiedAtMs = 1_700_000_000_000L,
        isVideo = video,
        aspectRatio = ratio,
    )

    private fun state(
        sections: List<DateSection>,
        zoom: Int = ZoomLevels.DEFAULT,
        sort: SortMode = SortMode(),
        loading: Boolean = false,
    ) = GalleryUiState(
        isLoading = loading,
        configured = true,
        photos = sections.flatMap { it.photos },
        sortMode = sort,
        zoomLevel = zoom,
        sections = sections,
    )

    private fun pxToDp(px: Int): Float = px / compose.density.density

    @Test
    fun tilesKeepRowHeightAndNaturalRatioAtEveryZoom() {
        val photos = listOf(
            photo("wide.jpg", ratio = 1.5),
            photo("tall.jpg", ratio = 0.5),
            photo("square.jpg", ratio = 1.0),
        )
        val uiState = mutableStateOf(
            state(listOf(DateSection("Monday, March 4, 2024", photos)), zoom = 0),
        )
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(uiState.value, emptyMap(), GalleryActions())
            }
        }

        // The label can be on both the date header and the top indicator pill.
        compose.onAllNodesWithText("Monday, March 4, 2024").onFirst().assertIsDisplayed()
        val gridWidthDp = pxToDp(compose.onNodeWithTag(GridTestTags.GRID).fetchSemanticsNode().size.width)
        var previousHeight = 0f

        for (zoom in ZoomLevels.MIN..ZoomLevels.MAX) {
            compose.runOnIdle { uiState.value = uiState.value.copy(zoomLevel = zoom) }
            compose.waitForIdle()

            val expectedHeight = ZoomLevels.rowHeightDp(zoom, gridWidthDp)
            assertTrue("row height grows at zoom $zoom", expectedHeight > previousHeight)
            previousHeight = expectedHeight

            val tiles = compose.onAllNodesWithTag(GridTestTags.TILE).fetchSemanticsNodes()
            assertTrue(tiles.isNotEmpty())
            val available = gridWidthDp - 4f
            val expectedWidths = listOf(1.5, 0.5, 1.0).map {
                min(it * expectedHeight, available.toDouble()).toFloat()
            }
            for ((index, tile) in tiles.withIndex()) {
                val size = tile.size
                assertEquals("tile height at zoom $zoom", expectedHeight, pxToDp(size.height), 1.5f)
                assertEquals("tile width at zoom $zoom", expectedWidths[index], pxToDp(size.width), 1.5f)
            }
        }
    }

    @Test
    fun zoomAndSortControlsSendActions() {
        val sections = listOf(DateSection("March 2024", listOf(photo("a.jpg"))))
        val uiState = mutableStateOf(state(sections, zoom = 2))
        val zooms = mutableListOf<Int>()
        val sorts = mutableListOf<SortMode>()
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    uiState.value,
                    emptyMap(),
                    GalleryActions(onZoom = { zooms.add(it) }, onSort = { sorts.add(it) }),
                )
            }
        }

        compose.onNodeWithTag(GridTestTags.ZOOM_IN).performClick()
        compose.onNodeWithTag(GridTestTags.ZOOM_OUT).performClick()
        assertEquals(listOf(3, 1), zooms)

        compose.onNodeWithTag(GridTestTags.SORT).performClick()
        compose.onNodeWithText("Name ↑").performClick()
        assertEquals(listOf(SortMode(SortField.NAME, SortOrder.ASCENDING)), sorts)

        compose.runOnIdle { uiState.value = uiState.value.copy(zoomLevel = ZoomLevels.MAX) }
        compose.waitForIdle()
        compose.onNodeWithTag(GridTestTags.ZOOM_IN).assertIsNotEnabled()
        compose.onNodeWithTag(GridTestTags.ZOOM_OUT).assertIsDisplayed()

        compose.runOnIdle { uiState.value = uiState.value.copy(zoomLevel = ZoomLevels.MIN) }
        compose.waitForIdle()
        compose.onNodeWithTag(GridTestTags.ZOOM_OUT).assertIsNotEnabled()
    }

    @Test
    fun showsLoadingAndEmptyStates() {
        val uiState = mutableStateOf(GalleryUiState(isLoading = true))
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(uiState.value, emptyMap(), GalleryActions())
            }
        }
        compose.onNodeWithText("Loading…").assertIsDisplayed()

        compose.runOnIdle { uiState.value = uiState.value.copy(isLoading = false) }
        compose.waitForIdle()
        compose.onNodeWithText("No photos here yet").assertIsDisplayed()
    }

    @Test
    fun clickingTileCallsPhotoCallback() {
        val photo = photo("a.jpg")
        var clicked: PhotoItem? = null
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    state(listOf(DateSection("March 2024", listOf(photo)))),
                    emptyMap(),
                    GalleryActions(onPhotoClick = { clicked = it }),
                )
            }
        }
        compose.onNodeWithTag(GridTestTags.TILE).performClick()
        assertEquals(photo, clicked)
    }

    @Test
    fun visiblePhotoRequestsAreBoundedAndChangeOnScroll() {
        val sections = List(100) { s ->
            DateSection("Day $s", List(3) { i -> photo("$s-$i.jpg", path = "/fixture/$s/$i.jpg") })
        }
        val requested = mutableListOf<List<String>>()
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    state(sections, zoom = 2),
                    emptyMap(),
                    GalleryActions(onVisiblePhotos = { list -> requested.add(list.map { it.path }) }),
                )
            }
        }
        compose.waitForIdle()

        val initial = requested.last()
        assertTrue("initial request should not be empty", initial.isNotEmpty())
        assertTrue("initial request should be bounded, was ${initial.size}", initial.size < 60)
        assertFalse(initial.any { it.startsWith("/fixture/99/") })

        compose.onNodeWithTag(GridTestTags.GRID).performScrollToIndex(100)
        compose.waitForIdle()

        val afterScroll = requested.last()
        assertTrue("scrolling requests new photos", afterScroll.any { it !in initial })
        assertTrue("scrolled request should stay bounded, was ${afterScroll.size}", afterScroll.size < 60)
        assertFalse(afterScroll.any { it.startsWith("/fixture/0/") })
        assertFalse(afterScroll.any { it.startsWith("/fixture/99/") })
    }

    @Test
    fun rotatedPhotoSwapsTileWidth() {
        val wide = photo("wide.jpg", ratio = 1.5)
        val uiState = mutableStateOf(
            state(listOf(DateSection("March 2024", listOf(wide))), zoom = 2),
        )
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(uiState.value, emptyMap(), GalleryActions())
            }
        }
        compose.waitForIdle()
        val gridWidthDp = pxToDp(compose.onNodeWithTag(GridTestTags.GRID).fetchSemanticsNode().size.width)
        val rowHeight = ZoomLevels.rowHeightDp(2, gridWidthDp)
        val normalWidth = pxToDp(compose.onNodeWithTag(GridTestTags.TILE).fetchSemanticsNode().size.width)
        assertEquals(min(1.5 * rowHeight, (gridWidthDp - 4f).toDouble()).toFloat(), normalWidth, 1.5f)

        compose.runOnIdle {
            uiState.value = uiState.value.copy(rotationTurns = mapOf(wide.path to 1))
        }
        compose.waitForIdle()
        val rotatedWidth = pxToDp(compose.onNodeWithTag(GridTestTags.TILE).fetchSemanticsNode().size.width)
        assertEquals(min((1.0 / 1.5) * rowHeight, (gridWidthDp - 4f).toDouble()).toFloat(), rotatedWidth, 1.5f)
    }

    @Test
    fun tabClicksSendActions() {
        val ui = mutableStateOf(state(listOf(DateSection("March 2024", listOf(photo("a.jpg")))), zoom = 2))
        val tabs = mutableListOf<GalleryTab>()
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    ui.value,
                    emptyMap(),
                    GalleryActions(onTab = {
                        tabs.add(it)
                        ui.value = ui.value.copy(tab = it)
                    }),
                )
            }
        }
        compose.onNodeWithTag(GridTestTags.TAB_FAVORITES).performClick()
        compose.onNodeWithTag(GridTestTags.TAB_ALBUMS).performClick()
        compose.onNodeWithTag(GridTestTags.TAB_PHOTOS).performClick()
        assertEquals(listOf(GalleryTab.FAVORITES, GalleryTab.ALBUMS, GalleryTab.PHOTOS), tabs)
    }

    @Test
    fun searchFieldSendsQueryAndCloseClearsIt() {
        val ui = mutableStateOf(state(listOf(DateSection("March 2024", listOf(photo("beach.jpg")))), zoom = 2))
        val queries = mutableListOf<String>()
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    ui.value,
                    emptyMap(),
                    GalleryActions(onSearchQuery = {
                        queries.add(it)
                        ui.value = ui.value.copy(searchQuery = it)
                    }),
                )
            }
        }
        compose.onNodeWithTag(GridTestTags.SEARCH_FIELD).assertDoesNotExist()
        compose.onNodeWithTag(GridTestTags.SEARCH).performClick()
        compose.onNodeWithTag(GridTestTags.SEARCH_FIELD).assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.SEARCH_FIELD).performTextInput("beach")
        assertTrue(queries.isNotEmpty())
        assertEquals("beach", queries.last())
        compose.onNodeWithTag(GridTestTags.SEARCH).performClick()
        compose.onNodeWithTag(GridTestTags.SEARCH_FIELD).assertDoesNotExist()
        assertEquals("", queries.last())
    }

    @Test
    fun favoritesAndSearchEmptyStates() {
        val ui = mutableStateOf(
            GalleryUiState(isLoading = false, configured = true, tab = GalleryTab.FAVORITES),
        )
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(ui.value, emptyMap(), GalleryActions())
            }
        }
        compose.onNodeWithText("No favorites yet").assertIsDisplayed()
        compose.onNodeWithText("Tap the heart icon on any photo to add it here.").assertIsDisplayed()

        compose.runOnIdle { ui.value = ui.value.copy(tab = GalleryTab.PHOTOS, searchQuery = "zzz") }
        compose.waitForIdle()
        compose.onNodeWithText("No photos match your search").assertIsDisplayed()
    }

    @Test
    fun albumsTabShowsCardsAndOpensAlbum() {
        val albums = listOf(
            Album(name = "2024", path = "2024", coverPhotoPath = "/fixture/a.jpg", photoCount = 3),
            Album(name = "Empty", path = "Empty", coverPhotoPath = "", photoCount = 0),
        )
        val opened = mutableListOf<String>()
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    GalleryUiState(isLoading = false, configured = true, tab = GalleryTab.ALBUMS, albums = albums),
                    emptyMap(),
                    GalleryActions(onAlbumClick = { opened.add(it) }),
                )
            }
        }
        compose.onNodeWithText("2024").assertIsDisplayed()
        compose.onNodeWithText("3 photos").assertIsDisplayed()
        compose.onNodeWithText("Empty").assertIsDisplayed()
        compose.onAllNodesWithTag(GridTestTags.ALBUM_CARD)[0].performClick()
        assertEquals(listOf("2024"), opened)
    }

    @Test
    fun albumDetailShowsGridAndBackButton() {
        val p = photo("a.jpg")
        val ui = mutableStateOf(
            GalleryUiState(
                isLoading = false,
                configured = true,
                tab = GalleryTab.ALBUMS,
                albumPath = "2024",
                photos = listOf(p),
                sections = listOf(DateSection("March 2024", listOf(p))),
            ),
        )
        var closed = 0
        var clicked: PhotoItem? = null
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    ui.value,
                    emptyMap(),
                    GalleryActions(onCloseAlbum = { closed++ }, onPhotoClick = { clicked = it }),
                )
            }
        }
        compose.onNodeWithText("2024").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.TAB_PHOTOS).assertDoesNotExist()
        compose.onNodeWithTag(GridTestTags.TILE).performClick()
        assertEquals(p, clicked)
        compose.onNodeWithTag(GridTestTags.BACK).performClick()
        assertEquals(1, closed)
    }

    @Test
    fun rescanButtonAndProgress() {
        val ui = mutableStateOf(GalleryUiState(isLoading = false, configured = true, isRescanning = true))
        var rescans = 0
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(ui.value, emptyMap(), GalleryActions(onRescan = { rescans++ }))
            }
        }
        compose.onNodeWithTag(GridTestTags.RESCAN_PROGRESS).assertExists()
        compose.onNodeWithTag(GridTestTags.RESCAN).performClick()
        assertEquals(1, rescans)
        compose.runOnIdle { ui.value = ui.value.copy(isRescanning = false) }
        compose.waitForIdle()
        compose.onNodeWithTag(GridTestTags.RESCAN_PROGRESS).assertDoesNotExist()
    }

    @Test
    fun selectionModeShowsBarAndSendsBulkActions() {
        val p1 = photo("a.jpg")
        val p2 = photo("b.jpg")
        val sections = listOf(DateSection("March 2024", listOf(p1, p2)))
        val ui = mutableStateOf(
            state(sections, zoom = 2).copy(
                selectionMode = true,
                selectedPaths = setOf(p1.path, p2.path),
                favoritePaths = setOf(p1.path, p2.path),
            ),
        )
        val calls = mutableListOf<String>()
        var bulkDelete = 0
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    ui.value,
                    emptyMap(),
                    GalleryActions(
                        onPhotoClick = { calls.add("open:${it.name}") },
                        onToggleSelected = { calls.add("toggle:${it.name}") },
                        onSelectAll = { calls.add("select-all") },
                        onDeselectAll = { calls.add("deselect-all") },
                        onClearSelection = { calls.add("clear") },
                        onBulkFavorite = { calls.add("fav:$it") },
                        onBulkDelete = { bulkDelete++ },
                    ),
                )
            }
        }
        compose.onNodeWithTag(GridTestTags.SELECTION_BAR).assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.SELECTION_COUNT).assertIsDisplayed()
        compose.onNodeWithText("2 selected").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.TAB_PHOTOS).assertDoesNotExist()
        compose.onNodeWithTag(GridTestTags.SELECT).assertDoesNotExist()

        compose.onAllNodesWithTag(GridTestTags.TILE)[1].performClick()
        assertEquals(listOf("toggle:b.jpg"), calls)

        compose.onNodeWithTag(GridTestTags.BULK_FAVORITE).performClick()
        assertTrue(calls.contains("fav:false"))
        compose.onNodeWithText("Deselect all").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.BULK_SELECT_ALL).performClick()
        assertTrue(calls.contains("deselect-all"))
        compose.onNodeWithTag(GridTestTags.SELECTION_CANCEL).performClick()
        assertTrue(calls.contains("clear"))
        compose.onNodeWithTag(GridTestTags.BULK_REMOVE).assertDoesNotExist()

        compose.onNodeWithTag(GridTestTags.BULK_TRASH).performClick()
        compose.onNodeWithText("Move to trash?").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.DIALOG_CANCEL).performClick()
        assertTrue(compose.onAllNodesWithText("Move to trash?").fetchSemanticsNodes().isEmpty())
        assertEquals(0, bulkDelete)
        compose.onNodeWithTag(GridTestTags.BULK_TRASH).performClick()
        compose.onNodeWithTag(GridTestTags.DIALOG_CONFIRM).performClick()
        assertEquals(1, bulkDelete)

        compose.runOnIdle { ui.value = ui.value.copy(favoritePaths = setOf(p1.path)) }
        compose.waitForIdle()
        compose.onNodeWithTag(GridTestTags.BULK_FAVORITE).performClick()
        assertTrue(calls.contains("fav:true"))
    }

    @Test
    fun selectionCountSelectAllAndCancelWorkWithPartialSelection() {
        val p1 = photo("a.jpg")
        val p2 = photo("b.jpg")
        val sections = listOf(DateSection("March 2024", listOf(p1, p2)))
        val ui = mutableStateOf(
            state(sections, zoom = 2).copy(
                selectionMode = true,
                selectedPaths = setOf(p1.path),
            ),
        )
        val calls = mutableListOf<String>()
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    ui.value,
                    emptyMap(),
                    GalleryActions(
                        onSelectAll = { calls.add("select-all") },
                        onDeselectAll = { calls.add("deselect-all") },
                        onClearSelection = { calls.add("clear") },
                    ),
                )
            }
        }
        compose.onNodeWithText("1 selected").assertIsDisplayed()
        compose.onNodeWithText("Select all").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.BULK_SELECT_ALL).performClick()
        assertEquals(listOf("select-all"), calls)
        compose.onNodeWithTag(GridTestTags.SELECTION_CANCEL).performClick()
        assertEquals(listOf("select-all", "clear"), calls)

        compose.runOnIdle { ui.value = ui.value.copy(selectedPaths = emptySet()) }
        compose.waitForIdle()
        compose.onNodeWithText("0 selected").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.BULK_FAVORITE).assertIsNotEnabled()
        compose.onNodeWithTag(GridTestTags.BULK_TRASH).assertIsNotEnabled()
    }

    @Test
    fun albumsRootLayoutMenuSendsLayoutChoicesAndListLayoutRendersRows() {
        val albums = listOf(Album("2024", "2024", "", 3))
        val collections = listOf(VirtualAlbum(3, "Trip", 2))
        val ui = mutableStateOf(
            GalleryUiState(
                isLoading = false,
                configured = true,
                tab = GalleryTab.ALBUMS,
                albums = albums,
                virtualAlbums = collections,
                albumLayout = "grid",
                collectionLayout = "grid",
            ),
        )
        val calls = mutableListOf<String>()
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    ui.value,
                    emptyMap(),
                    GalleryActions(
                        onSetAlbumLayout = { calls.add("album:$it") },
                        onSetCollectionLayout = { calls.add("collection:$it") },
                    ),
                )
            }
        }
        compose.onNodeWithText("Collections").assertIsDisplayed()
        compose.onNodeWithText("Folders").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.ALBUM_LAYOUT).performClick()
        compose.onNodeWithText("Albums: List").performClick()
        compose.onNodeWithTag(GridTestTags.ALBUM_LAYOUT).performClick()
        compose.onNodeWithText("Collections: List").performClick()
        assertEquals(listOf("album:list", "collection:list"), calls)

        compose.runOnIdle {
            ui.value = ui.value.copy(albumLayout = "list", collectionLayout = "list")
        }
        compose.waitForIdle()
        compose.onNodeWithText("Collections").assertIsDisplayed()
        compose.onNodeWithText("Folders").assertIsDisplayed()
        compose.onNodeWithText("3 photos").assertIsDisplayed()
        compose.onNodeWithText("Trip").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.ALBUM_CARD).assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.COLLECTION_CARD).assertIsDisplayed()
    }

    @Test
    fun selectionBarCollectionAndAlbumChoosersAndRemove() {
        val p = photo("a.jpg")
        val sections = listOf(DateSection("March 2024", listOf(p)))
        val ui = mutableStateOf(
            state(sections, zoom = 2).copy(
                selectionMode = true,
                selectedPaths = setOf(p.path),
                albums = listOf(Album("2024", "2024", p.path, 1), Album("Photos", "", p.path, 1)),
                virtualAlbums = listOf(VirtualAlbum(7, "Trip", 2)),
            ),
        )
        val added = mutableListOf<Long>()
        val moved = mutableListOf<String>()
        var removed = 0
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    ui.value,
                    emptyMap(),
                    GalleryActions(
                        onBulkAddToCollection = { added.add(it) },
                        onBulkMoveToAlbum = { moved.add(it) },
                        onBulkRemoveFromCollection = { removed++ },
                    ),
                )
            }
        }
        compose.onNodeWithTag(GridTestTags.BULK_COLLECTION).performClick()
        compose.onNodeWithText("Trip (2)").performClick()
        assertEquals(listOf(7L), added)

        compose.onNodeWithTag(GridTestTags.BULK_ALBUM).performClick()
        compose.onNodeWithText("2024").performClick()
        assertEquals(listOf("2024"), moved)

        compose.onNodeWithTag(GridTestTags.BULK_REMOVE).assertDoesNotExist()
        compose.runOnIdle { ui.value = ui.value.copy(collectionId = 7, collectionName = "Trip") }
        compose.waitForIdle()
        compose.onNodeWithTag(GridTestTags.BULK_REMOVE).performClick()
        assertEquals(1, removed)
    }

    @Test
    fun selectButtonAndLongPressStartSelection() {
        val p = photo("a.jpg")
        val ui = mutableStateOf(state(listOf(DateSection("March 2024", listOf(p))), zoom = 2))
        var toggles = 0
        val entered = mutableListOf<String>()
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    ui.value,
                    emptyMap(),
                    GalleryActions(
                        onToggleSelectionMode = { toggles++ },
                        onEnterSelection = { entered.add(it.path) },
                    ),
                )
            }
        }
        compose.onNodeWithTag(GridTestTags.SELECT).performClick()
        assertEquals(1, toggles)
        compose.onNodeWithTag(GridTestTags.TILE).performTouchInput { longClick() }
        assertEquals(listOf(p.path), entered)
    }

    @Test
    fun albumsRootShowsCollectionsAndNewCollectionDialog() {
        val albums = listOf(Album("2024", "2024", "", 1))
        val collections = listOf(VirtualAlbum(3, "Trip", 2))
        val ui = mutableStateOf(
            GalleryUiState(
                isLoading = false,
                configured = true,
                tab = GalleryTab.ALBUMS,
                albums = albums,
                virtualAlbums = collections,
            ),
        )
        val opened = mutableListOf<String>()
        val created = mutableListOf<String>()
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    ui.value,
                    emptyMap(),
                    GalleryActions(
                        onOpenCollection = { id, name -> opened.add("$id:$name") },
                        onNewCollection = { created.add(it) },
                    ),
                )
            }
        }
        compose.onNodeWithText("Collections").assertIsDisplayed()
        compose.onNodeWithText("Folders").assertIsDisplayed()
        compose.onNodeWithText("Trip").assertIsDisplayed()
        compose.onNodeWithText("2024").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.COLLECTION_CARD).performClick()
        assertEquals(listOf("3:Trip"), opened)

        compose.onNodeWithTag(GridTestTags.NEW_COLLECTION).performClick()
        compose.onNodeWithTag(GridTestTags.DIALOG_INPUT).performTextInput("Best")
        compose.onNodeWithTag(GridTestTags.DIALOG_CONFIRM).performClick()
        assertEquals(listOf("Best"), created)
        compose.onNodeWithTag(GridTestTags.DIALOG_INPUT).assertDoesNotExist()
    }

    @Test
    fun collectionDetailShowsActionsAndEmptyState() {
        val p = photo("a.jpg")
        val ui = mutableStateOf(
            GalleryUiState(
                isLoading = false,
                configured = true,
                tab = GalleryTab.ALBUMS,
                photos = listOf(p),
                sections = listOf(DateSection("March 2024", listOf(p))),
                collectionId = 3,
                collectionName = "Trip",
                collectionPaths = setOf(p.path),
            ),
        )
        var closed = 0
        val renamed = mutableListOf<Pair<Long, String>>()
        val deleted = mutableListOf<Long>()
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    ui.value,
                    emptyMap(),
                    GalleryActions(
                        onCloseCollection = { closed++ },
                        onRenameCollection = { id, name -> renamed.add(id to name) },
                        onDeleteCollection = { deleted.add(it) },
                    ),
                )
            }
        }
        compose.onNodeWithText("Trip").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.COLLECTION_ACTIONS).performClick()
        compose.onNodeWithText("Rename collection").performClick()
        compose.onNodeWithTag(GridTestTags.DIALOG_INPUT).performTextReplacement("Summer")
        compose.onNodeWithTag(GridTestTags.DIALOG_CONFIRM).performClick()
        assertEquals(listOf(3L to "Summer"), renamed)

        compose.onNodeWithTag(GridTestTags.COLLECTION_ACTIONS).performClick()
        compose.onNodeWithText("Delete collection").performClick()
        compose.onNodeWithText("Delete collection?").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.DIALOG_CONFIRM).performClick()
        assertEquals(listOf(3L), deleted)

        compose.onNodeWithTag(GridTestTags.BACK).performClick()
        assertEquals(1, closed)

        compose.runOnIdle {
            ui.value = ui.value.copy(photos = emptyList(), sections = emptyList(), collectionPaths = emptySet())
        }
        compose.waitForIdle()
        compose.onNodeWithText("This collection is empty").assertIsDisplayed()
    }

    @Test
    fun albumDetailActionsSendRenameDissolveDelete() {
        val p = photo("a.jpg")
        val ui = mutableStateOf(
            state(listOf(DateSection("March 2024", listOf(p))), zoom = 2).copy(
                tab = GalleryTab.ALBUMS,
                albumPath = "2024",
                albums = listOf(Album("2024", "2024", p.path, 1)),
            ),
        )
        val renamed = mutableListOf<Pair<String, String>>()
        val dissolved = mutableListOf<String>()
        val deleted = mutableListOf<String>()
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    ui.value,
                    emptyMap(),
                    GalleryActions(
                        onRenameAlbum = { path, name -> renamed.add(path to name) },
                        onDissolveAlbum = { dissolved.add(it) },
                        onDeleteAlbum = { deleted.add(it) },
                    ),
                )
            }
        }
        compose.onNodeWithTag(GridTestTags.ALBUM_ACTIONS).performClick()
        compose.onNodeWithText("Rename album").performClick()
        compose.onNodeWithTag(GridTestTags.DIALOG_INPUT).performTextReplacement("Trip")
        compose.onNodeWithTag(GridTestTags.DIALOG_CONFIRM).performClick()
        assertEquals(listOf("2024" to "Trip"), renamed)

        compose.onNodeWithTag(GridTestTags.ALBUM_ACTIONS).performClick()
        compose.onNodeWithText("Move contents to Photos").performClick()
        compose.onNodeWithText("Dissolve album?").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.DIALOG_CONFIRM).performClick()
        assertEquals(listOf("2024"), dissolved)

        compose.onNodeWithTag(GridTestTags.ALBUM_ACTIONS).performClick()
        compose.onNodeWithText("Delete album and photos").performClick()
        compose.onNodeWithText("Delete album?").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.DIALOG_CONFIRM).performClick()
        assertEquals(listOf("2024"), deleted)
    }

    @Test
    fun trashTabListsItemsRestoresAndEmpties() {
        val entry = TrashEntry("/lib/.trash/123_a.jpg", "/lib/2024/a.jpg", 1_700_000_000_000L)
        val ui = mutableStateOf(
            GalleryUiState(
                isLoading = false,
                configured = true,
                tab = GalleryTab.TRASH,
                trashItems = listOf(entry),
            ),
        )
        val restored = mutableListOf<TrashEntry>()
        var emptied = 0
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    ui.value,
                    emptyMap(),
                    GalleryActions(
                        onRestoreTrash = { restored.add(it) },
                        onEmptyTrash = { emptied++ },
                    ),
                )
            }
        }
        compose.onNodeWithText("Trash (1)").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.TRASH_ITEM).assertExists()
        compose.onNodeWithText("a.jpg").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.TAB_TRASH).assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.TRASH_RESTORE).performClick()
        assertEquals(listOf(entry), restored)

        compose.onNodeWithTag(GridTestTags.EMPTY_TRASH).performClick()
        compose.onNodeWithText("Empty trash?").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.DIALOG_CANCEL).performClick()
        assertEquals(0, emptied)
        compose.onNodeWithTag(GridTestTags.EMPTY_TRASH).performClick()
        compose.onNodeWithTag(GridTestTags.DIALOG_CONFIRM).performClick()
        assertEquals(1, emptied)

        compose.runOnIdle { ui.value = ui.value.copy(trashItems = emptyList()) }
        compose.waitForIdle()
        compose.onNodeWithText("Trash is empty").assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.EMPTY_TRASH).assertDoesNotExist()
    }

    @Test
    fun moreTabOpensMenuAndSendsNavigationCallbacks() {
        val calls = mutableListOf<String>()
        val sections = listOf(DateSection("March 2024", listOf(photo("a.jpg"))))
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    state(sections, zoom = 2),
                    emptyMap(),
                    GalleryActions(
                        onImportPick = { calls.add("import") },
                        onOpenMap = { calls.add("map") },
                        onOpenDuplicates = { calls.add("duplicates") },
                        onOpenSettings = { calls.add("settings") },
                    ),
                )
            }
        }
        compose.onNodeWithTag(GridTestTags.MORE_TAB).assertIsDisplayed()

        fun openAndClick(item: String) {
            compose.onNodeWithTag(GridTestTags.MORE_TAB).performClick()
            compose.onNodeWithText(item).performClick()
        }
        openAndClick("Import photos")
        openAndClick("Map")
        openAndClick("Find duplicates")
        openAndClick("Settings")
        assertEquals(listOf("import", "map", "duplicates", "settings"), calls)
    }

    @Test
    fun driveMissingBannerShowsAndTapRescans() {
        var rescans = 0
        val sections = listOf(DateSection("March 2024", listOf(photo("a.jpg"))))
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    state(sections, zoom = 2).copy(driveMissing = true),
                    emptyMap(),
                    GalleryActions(onRescan = { rescans++ }),
                )
            }
        }
        compose.onNodeWithTag(GridTestTags.DRIVE_BANNER).assertIsDisplayed()
        compose.onNodeWithTag(GridTestTags.DRIVE_BANNER).performClick()
        assertEquals(1, rescans)
    }

    @Test
    fun selectionBarHasShareAndDownloadActions() {
        val p = photo("a.jpg")
        val calls = mutableListOf<String>()
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    state(listOf(DateSection("March 2024", listOf(p))), zoom = 2).copy(
                        selectionMode = true,
                        selectedPaths = setOf(p.path),
                    ),
                    emptyMap(),
                    GalleryActions(
                        onShareSelected = { calls.add("share") },
                        onExportSelected = { calls.add("download") },
                    ),
                )
            }
        }
        compose.onNodeWithTag(GridTestTags.BULK_SHARE).performClick()
        compose.onNodeWithTag(GridTestTags.BULK_DOWNLOAD).performClick()
        assertEquals(listOf("share", "download"), calls)
    }

    @Test
    fun showsVideoBadgeAndPlaceholders() {
        compose.setContent {
            PortaGalleryTheme {
                GalleryContent(
                    state(
                        listOf(
                            DateSection(
                                "March 2024",
                                listOf(photo("clip.mp4", video = true), photo("still.jpg")),
                            ),
                        ),
                    ),
                    emptyMap(),
                    GalleryActions(),
                )
            }
        }
        compose.onNodeWithText("VIDEO").assertIsDisplayed()
        compose.onNodeWithText("▶").assertIsDisplayed()
        compose.onNodeWithText("…").assertIsDisplayed()
    }

    @Test
    fun videoBadgeStaysVisibleWithThumbnail() {
        val clip = photo("clip.mp4", video = true)
        val thumb = File.createTempFile("video-thumb", ".png")
        val bitmap = Bitmap.createBitmap(64, 64, Bitmap.Config.ARGB_8888)
        bitmap.eraseColor(Color.rgb(40, 90, 220))
        FileOutputStream(thumb).use { bitmap.compress(Bitmap.CompressFormat.PNG, 100, it) }
        try {
            compose.setContent {
                PortaGalleryTheme {
                    GalleryContent(
                        state(listOf(DateSection("March 2024", listOf(clip)))),
                        mapOf(clip.path to thumb),
                        GalleryActions(),
                    )
                }
            }
            compose.waitForIdle()
            compose.waitUntil(timeoutMillis = 5_000) {
                compose.onAllNodesWithContentDescription("clip.mp4")
                    .fetchSemanticsNodes().isNotEmpty()
            }
            compose.onNodeWithText("VIDEO").assertIsDisplayed()
        } finally {
            thumb.delete()
        }
    }
}
