package com.photoalbum.photo_gallery.data

import java.io.File
import java.nio.file.Files
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

class ConfigStoreTest {
    private lateinit var dir: File
    private lateinit var file: File
    private lateinit var store: ConfigStore

    @Before
    fun setUp() {
        dir = Files.createTempDirectory("config-test").toFile()
        file = File(dir, "config.json")
        store = ConfigStore(file)
    }

    @After
    fun tearDown() {
        dir.deleteRecursively()
    }

    @Test
    fun missingFileReturnsDefaults() {
        val config = store.load()
        assertNull(config.libraryPath)
        assertFalse(config.showHiddenFolders)
        assertEquals("system", config.themeMode)
        assertEquals("blue", config.accentColor)
        assertEquals("grid", config.albumLayout)
        assertEquals("grid", config.collectionLayout)
        assertFalse(config.hasLibrary)
        assertFalse(config.isConfigured)
    }

    @Test
    fun savesAndReloadsThemeAndAccent() {
        file.writeText("""{"futureKey":42}""")
        store.saveThemeMode("dark")
        store.saveAccentColor("violet")

        val loaded = ConfigStore(file).load()
        assertEquals("dark", loaded.themeMode)
        assertEquals("violet", loaded.accentColor)
        val text = file.readText()
        assertTrue(text.contains("\"theme\":\"dark\""))
        assertTrue(text.contains("\"accentColor\":\"violet\""))
        assertTrue(text.contains("\"futureKey\":42"))
    }

    @Test
    fun loadsThemeAndAccentFromFile() {
        file.writeText("""{"theme":"light","accentColor":"green"}""")
        val loaded = store.load()
        assertEquals("light", loaded.themeMode)
        assertEquals("green", loaded.accentColor)
    }

    @Test
    fun savesAndReloadsAlbumAndCollectionLayout() {
        file.writeText("""{"futureKey":42}""")
        store.saveAlbumLayout("list")
        store.saveCollectionLayout("list")

        val loaded = ConfigStore(file).load()
        assertEquals("list", loaded.albumLayout)
        assertEquals("list", loaded.collectionLayout)
        val text = file.readText()
        assertTrue(text.contains("\"albumLayout\":\"list\""))
        assertTrue(text.contains("\"collectionLayout\":\"list\""))
        assertTrue(text.contains("\"futureKey\":42"))

        store.saveAlbumLayout("mosaic")
        assertEquals("grid", store.load().albumLayout)
    }

    @Test
    fun unknownLayoutValuesFallBackToGrid() {
        file.writeText("""{"albumLayout":"mosaic","collectionLayout":"list"}""")
        val loaded = store.load()
        assertEquals("grid", loaded.albumLayout)
        assertEquals("list", loaded.collectionLayout)
    }

    @Test
    fun savesAndReloadsLibraryPath() {
        val library = File(dir, "library").apply { mkdirs() }
        store.saveLibraryPath(library.path)

        val loaded = ConfigStore(file).load()
        assertEquals(library.path, loaded.libraryPath)
        assertTrue(loaded.hasLibrary)
        assertTrue(loaded.isConfigured)
        assertFalse(loaded.showHiddenFolders)
    }

    @Test
    fun configuredIsFalseWhenFolderDoesNotExist() {
        store.saveLibraryPath(File(dir, "missing").path)
        val loaded = store.load()
        assertTrue(loaded.hasLibrary)
        assertFalse(loaded.isConfigured)
    }

    @Test
    fun savingHiddenFlagKeepsLibraryPath() {
        store.saveLibraryPath("/photos")
        store.saveShowHiddenFolders(true)

        val loaded = ConfigStore(file).load()
        assertEquals("/photos", loaded.libraryPath)
        assertTrue(loaded.showHiddenFolders)
    }

    @Test
    fun keepsUnknownKeysFromNewerVersions() {
        file.writeText("""{"libraryPath":"/a","showHiddenFolders":true,"futureKey":42}""")
        store.saveShowHiddenFolders(false)
        store.saveLibraryPath("/b")

        val text = file.readText()
        assertTrue(text.contains("\"futureKey\":42"))
        assertFalse(text.contains("showHiddenFolders\":true"))
        val loaded = store.load()
        assertEquals("/b", loaded.libraryPath)
        assertFalse(loaded.showHiddenFolders)
    }

    @Test
    fun corruptFileReturnsDefaultsAndCanBeOverwritten() {
        file.writeText("{not json")
        assertNull(store.load().libraryPath)

        store.saveLibraryPath("/photos")
        assertEquals("/photos", ConfigStore(file).load().libraryPath)
    }

    @Test
    fun nonObjectJsonReturnsDefaults() {
        file.writeText("[1,2,3]")
        assertNull(store.load().libraryPath)
        assertFalse(store.load().showHiddenFolders)
    }

    @Test
    fun writeLeavesNoTempFiles() {
        store.saveLibraryPath("/photos")
        store.saveShowHiddenFolders(true)

        val names = dir.list()!!.toList()
        assertEquals(listOf("config.json"), names)
    }
}
