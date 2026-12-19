package com.photoalbum.photo_gallery.ui

import androidx.compose.runtime.mutableStateOf
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onAllNodesWithTag
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onFirst
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollToIndex
import androidx.compose.ui.test.performTextInput
import com.photoalbum.photo_gallery.data.model.PhotoItem
import com.photoalbum.photo_gallery.ui.grid.DateSection
import com.photoalbum.photo_gallery.ui.grid.SortField
import com.photoalbum.photo_gallery.ui.grid.SortMode
import com.photoalbum.photo_gallery.ui.grid.SortOrder
import com.photoalbum.photo_gallery.ui.grid.ZoomLevels
import com.photoalbum.photo_gallery.ui.library.Album
import com.photoalbum.photo_gallery.ui.library.GalleryTab
import java.io.File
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

        for (zoom in 0..3) {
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
        val uiState = mutableStateOf(state(sections, zoom = 1))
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
        assertEquals(listOf(2, 0), zooms)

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
                    state(sections, zoom = 1),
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
        val ui = mutableStateOf(state(listOf(DateSection("March 2024", listOf(photo("a.jpg")))), zoom = 1))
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
        val ui = mutableStateOf(state(listOf(DateSection("March 2024", listOf(photo("beach.jpg")))), zoom = 1))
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
}
