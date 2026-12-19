package com.photoalbum.photo_gallery.ui.viewer

import androidx.compose.runtime.mutableStateOf
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performTextInput
import com.photoalbum.photo_gallery.data.model.PhotoItem
import com.photoalbum.photo_gallery.ui.GalleryUiState
import com.photoalbum.photo_gallery.ui.PortaGalleryTheme
import com.photoalbum.photo_gallery.ui.ViewerUiState
import com.photoalbum.photo_gallery.ui.grid.DateSection
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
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
class ViewerScreenTest {
    @get:Rule
    val compose = createComposeRule()

    private fun photo(name: String, size: Long = 1572864L) = PhotoItem(
        path = "/fixture/$name",
        name = name,
        album = "Trip",
        sizeBytes = size,
        modifiedAtMs = 1_700_000_000_000L,
        isVideo = false,
        aspectRatio = 1.5,
        dateTakenMs = 1_700_000_000_000L,
    )

    private val first = photo("a.jpg")
    private val second = photo("b.jpg")

    private fun galleryState(
        favorites: Set<String> = emptySet(),
        rotations: Map<String, Int> = emptyMap(),
        dateOverrides: Map<String, Long> = emptyMap(),
    ) = GalleryUiState(
        isLoading = false,
        configured = true,
        photos = listOf(first, second),
        sections = listOf(DateSection("March 2024", listOf(first, second))),
        favoritePaths = favorites,
        rotationTurns = rotations,
        dateOverrides = dateOverrides,
    )

    private fun setViewerContent(
        state: GalleryUiState = galleryState(favorites = setOf(first.path)),
        viewerIndex: Int = 0,
        actions: ViewerActions = ViewerActions(),
        viewerPhotos: List<PhotoItem> = listOf(first, second),
    ): androidx.compose.runtime.MutableState<ViewerUiState?> {
        val viewerState: androidx.compose.runtime.MutableState<ViewerUiState?> =
            mutableStateOf(ViewerUiState(viewerPhotos, viewerIndex))
        compose.setContent {
            PortaGalleryTheme {
                ViewerContent(state, viewerState.value, actions)
            }
        }
        return viewerState
    }

    @Test
    fun showsCurrentPhotoFavoriteStateAndInfoPanel() {
        setViewerContent()
        compose.onNodeWithTag(ViewerTestTags.PHOTO_NAME).assertTextEquals("a.jpg")
        compose.onNodeWithTag(ViewerTestTags.FAVORITE).assertTextEquals("♥")

        compose.onNodeWithTag(ViewerTestTags.INFO_PANEL).assertDoesNotExist()
        compose.onNodeWithTag(ViewerTestTags.INFO).performClick()
        compose.onNodeWithTag(ViewerTestTags.INFO_PANEL).assertIsDisplayed()
        compose.onNodeWithText("1.5 MB").assertIsDisplayed()
        compose.onNodeWithText("Trip").assertIsDisplayed()
        compose.onNodeWithText("Date taken").assertIsDisplayed()
        compose.onNodeWithText("/fixture/a.jpg").assertIsDisplayed()
        compose.onNodeWithTag(ViewerTestTags.CLEAR_DATE).assertDoesNotExist()
        compose.onNodeWithTag(ViewerTestTags.EDIT_DATE).assertIsDisplayed()

        compose.onNodeWithTag(ViewerTestTags.INFO).performClick()
        compose.onNodeWithTag(ViewerTestTags.INFO_PANEL).assertDoesNotExist()
    }

    @Test
    fun buttonsSendActionsAndDeleteNeedsConfirm() {
        val favorites = mutableListOf<String>()
        val rotations = mutableListOf<Int>()
        var closes = 0
        var deletes = 0
        setViewerContent(
            actions = ViewerActions(
                onClose = { closes++ },
                onToggleFavorite = { favorites.add(it) },
                onRotate = { rotations.add(it) },
                onDelete = { deletes++ },
            ),
        )

        compose.onNodeWithTag(ViewerTestTags.CLOSE).performClick()
        compose.onNodeWithTag(ViewerTestTags.FAVORITE).performClick()
        compose.onNodeWithTag(ViewerTestTags.ROTATE_LEFT).performClick()
        compose.onNodeWithTag(ViewerTestTags.ROTATE_RIGHT).performClick()
        assertEquals(1, closes)
        assertEquals(listOf(first.path), favorites)
        assertEquals(listOf(-1, 1), rotations)

        compose.onNodeWithTag(ViewerTestTags.DELETE).performClick()
        compose.onNodeWithText("Move to trash?").assertIsDisplayed()
        compose.onNodeWithTag(ViewerTestTags.CANCEL_DELETE).performClick()
        compose.onNodeWithText("Move to trash?").assertDoesNotExist()
        assertEquals(0, deletes)

        compose.onNodeWithTag(ViewerTestTags.DELETE).performClick()
        compose.onNodeWithTag(ViewerTestTags.CONFIRM_DELETE).performClick()
        compose.onNodeWithText("Move to trash?").assertDoesNotExist()
        assertEquals(1, deletes)
    }

    @Test
    fun dateCanBeEditedAndOverrideCleared() {
        val dates = mutableListOf<Long?>()
        setViewerContent(
            state = galleryState(dateOverrides = mapOf(first.path to 1_700_000_000_000L)),
            actions = ViewerActions(onDateTaken = { dates.add(it) }),
        )
        compose.onNodeWithTag(ViewerTestTags.INFO).performClick()
        compose.onNodeWithTag(ViewerTestTags.CLEAR_DATE).assertIsDisplayed()
        compose.onNodeWithTag(ViewerTestTags.CLEAR_DATE).performClick()
        assertEquals(listOf<Long?>(null), dates)

        compose.onNodeWithTag(ViewerTestTags.EDIT_DATE).performClick()
        compose.onNodeWithTag(ViewerTestTags.DATE_CONFIRM).assertIsDisplayed()
        compose.onNodeWithTag(ViewerTestTags.DATE_CANCEL).performClick()
        compose.onNodeWithTag(ViewerTestTags.DATE_CONFIRM).assertDoesNotExist()
        assertEquals(1, dates.size)

        compose.onNodeWithTag(ViewerTestTags.EDIT_DATE).performClick()
        compose.onNodeWithTag(ViewerTestTags.DATE_CONFIRM).performClick()
        assertEquals(2, dates.size)
        assertNotNull(dates[1])
        assertTrue(dates[1]!! > 0L)
    }

    @Test
    fun shareAndDownloadButtonsSendCallbacks() {
        val actions = mutableListOf<String>()
        setViewerContent(actions = ViewerActions(
            onShare = { actions.add("share:$it") },
            onDownload = { actions.add("download:$it") },
        ))
        compose.onNodeWithTag(ViewerTestTags.SHARE).performClick()
        compose.onNodeWithTag(ViewerTestTags.DOWNLOAD).performClick()
        assertEquals(listOf("share:${first.path}", "download:${first.path}"), actions)
    }

    @Test
    fun videoShowsPlayerInsteadOfImage() {
        val video = PhotoItem(
            path = "/fixture/clip.mp4",
            name = "clip.mp4",
            album = "",
            sizeBytes = 100,
            modifiedAtMs = 1_700_000_000_000L,
            isVideo = true,
        )
        setViewerContent(state = galleryState(), viewerPhotos = listOf(video))
        compose.onNodeWithTag(ViewerTestTags.VIDEO).assertExists()
    }

    @Test
    fun notesCanBeEditedAndSaved() {
        val saved = mutableListOf<Triple<String, List<String>, String>>()
        setViewerContent(actions = ViewerActions(onSaveNotes = { path, tags, comment ->
            saved.add(Triple(path, tags, comment))
        }))
        compose.onNodeWithTag(ViewerTestTags.INFO).performClick()
        compose.onNodeWithText("Tags & comment").assertIsDisplayed()
        compose.onNodeWithTag(ViewerTestTags.EDIT_NOTES).performClick()
        compose.onNodeWithTag(ViewerTestTags.NOTES_TAGS).assertIsDisplayed()

        compose.onNodeWithTag(ViewerTestTags.NOTES_TAGS).performTextInput("beach, family, , beach")
        compose.onNodeWithTag(ViewerTestTags.NOTES_COMMENT).performTextInput("Sunset at the pier")
        compose.onNodeWithTag(ViewerTestTags.NOTES_SAVE).performClick()
        compose.onNodeWithTag(ViewerTestTags.NOTES_TAGS).assertDoesNotExist()
        assertEquals(listOf(Triple(first.path, listOf("beach", "family"), "Sunset at the pier")), saved)

        compose.onNodeWithTag(ViewerTestTags.EDIT_NOTES).performClick()
        compose.onNodeWithTag(ViewerTestTags.NOTES_CANCEL).performClick()
        compose.onNodeWithTag(ViewerTestTags.NOTES_TAGS).assertDoesNotExist()
        assertEquals(1, saved.size)
    }

    @Test
    fun indexChangeShowsOtherPhoto() {
        val viewerState = setViewerContent()
        compose.onNodeWithTag(ViewerTestTags.PHOTO_NAME).assertTextEquals("a.jpg")
        compose.runOnIdle { viewerState.value = viewerState.value!!.copy(index = 1) }
        compose.waitForIdle()
        compose.onNodeWithTag(ViewerTestTags.PHOTO_NAME).assertTextEquals("b.jpg")
    }

    @Test
    fun rotationMapDoesNotHideControls() {
        setViewerContent(galleryState(rotations = mapOf(first.path to 1)))
        compose.onNodeWithTag(ViewerTestTags.ROTATE_LEFT).assertIsDisplayed()
        compose.onNodeWithTag(ViewerTestTags.ROTATE_RIGHT).assertIsDisplayed()
        compose.onNodeWithTag(ViewerTestTags.PHOTO_NAME).assertTextEquals("a.jpg")
    }
}
