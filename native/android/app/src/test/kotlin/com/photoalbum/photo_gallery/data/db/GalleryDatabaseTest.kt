package com.photoalbum.photo_gallery.data.db

import android.database.sqlite.SQLiteDatabase
import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File
import java.nio.file.Files
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class GalleryDatabaseTest {
    private lateinit var dir: File
    private lateinit var dbFile: File
    private var database: GalleryDatabase? = null

    @Before
    fun setUp() {
        dir = Files.createTempDirectory("gallery-db-test").toFile()
        dbFile = File(dir, "photo_gallery.db")
    }

    @After
    fun tearDown() {
        database?.close()
        dir.deleteRecursively()
    }

    private fun open(): GalleryDatabase {
        val db = GalleryDatabase(dbFile)
        database = db
        return db
    }

    private fun schemaStatements(): List<String> {
        val file = File("../../docs/schema-v9.sql")
        assertTrue("Missing ${file.absolutePath}", file.isFile)
        return file.readText()
            .lineSequence()
            .filterNot { it.trimStart().startsWith("--") }
            .joinToString("\n")
            .split(';')
            .map { it.trim() }
            .filter { it.isNotEmpty() }
    }

    private fun tableInfo(db: SQLiteDatabase, table: String): List<String> {
        val out = mutableListOf<String>()
        db.rawQuery("PRAGMA table_info($table)", null).use { c ->
            while (c.moveToNext()) {
                out.add(
                    listOf(
                        c.getString(1),
                        c.getString(2),
                        c.getInt(3).toString(),
                        if (c.isNull(4)) "null" else c.getString(4),
                        c.getInt(5).toString(),
                    ).joinToString("|"),
                )
            }
        }
        return out
    }

    private fun tableNames(db: SQLiteDatabase): Set<String> {
        val out = linkedSetOf<String>()
        db.rawQuery(
            "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%' AND name != 'android_metadata'",
            null,
        ).use { c ->
            while (c.moveToNext()) out.add(c.getString(0))
        }
        return out
    }

    private fun createRawFlutterDb(version: Int = 9): SQLiteDatabase {
        val db = SQLiteDatabase.openOrCreateDatabase(dbFile, null)
        for (sql in schemaStatements()) db.execSQL(sql)
        db.version = version
        return db
    }

    @Test
    fun createsSchemaThatMatchesFrozenSpec() {
        val appDb = open().db()
        assertEquals(9, appDb.version)

        val reference = SQLiteDatabase.openOrCreateDatabase(File(dir, "reference.db"), null)
        try {
            for (sql in schemaStatements()) reference.execSQL(sql)
            assertEquals(tableNames(reference), tableNames(appDb))
            for (table in tableNames(reference)) {
                assertEquals("columns of $table", tableInfo(reference, table), tableInfo(appDb, table))
            }
        } finally {
            reference.close()
        }
    }

    @Test
    fun dataSurvivesCloseAndReopen() {
        val first = open()
        first.addFavorite("/a.jpg", 100L)
        first.close()

        val second = open()
        assertEquals(setOf("/a.jpg"), second.favoritePaths())
        assertEquals(9, second.db().version)
    }

    @Test
    fun favoritesAddRemoveAndReplace() {
        val db = open()
        db.addFavorite("/a.jpg", 100L)
        db.addFavorite("/a.jpg", 200L)
        db.addFavorite("/b.jpg", 300L)

        assertEquals(setOf("/a.jpg", "/b.jpg"), db.favoritePaths())
        db.removeFavorite("/a.jpg")
        assertEquals(setOf("/b.jpg"), db.favoritePaths())
    }

    @Test
    fun notesStoreTagsAsCommaListAndTrimComment() {
        val db = open()
        db.saveNotes("/a.jpg", listOf("beach", "summer"), "  Nice view  ")
        db.saveNotes("/b.jpg", emptyList(), "")
        db.saveNotes("/c.jpg", listOf("x"), "c")

        assertEquals(listOf("beach", "summer"), db.allNotes()["/a.jpg"]!!.tags)
        assertEquals("Nice view", db.allNotes()["/a.jpg"]!!.comment)
        assertEquals(emptyList<String>(), db.allNotes()["/b.jpg"]!!.tags)

        db.removeNotes("/a.jpg")
        assertFalse(db.allNotes().containsKey("/a.jpg"))
        assertEquals(setOf("/b.jpg", "/c.jpg"), db.allNotes().keys)
    }

    @Test
    fun notesReadsFlutterStyleTagsWithSpaces() {
        val db = open()
        db.db().execSQL("INSERT INTO notes (path, tags, comment) VALUES ('/a.jpg', ' beach , ,summer ', ' hi ')")
        val notes = db.allNotes()
        assertEquals(listOf("beach", "summer"), notes["/a.jpg"]!!.tags)
        assertEquals("hi", notes["/a.jpg"]!!.comment)
    }

    @Test
    fun virtualAlbumsCrud() {
        val db = open()
        val id1 = db.createVirtualAlbum("Trips")
        val id2 = db.createVirtualAlbum("Family")

        db.addToVirtualAlbum(id1, listOf("/a.jpg", "/b.jpg"))
        db.addToVirtualAlbum(id1, listOf("/b.jpg", "/c.jpg"))
        assertEquals(setOf("/a.jpg", "/b.jpg", "/c.jpg"), db.virtualAlbumItems(id1))

        db.renameVirtualAlbum(id1, "Holidays")
        assertEquals(
            listOf(VirtualAlbum(id1, "Holidays", 3), VirtualAlbum(id2, "Family", 0)),
            db.virtualAlbums(),
        )

        db.removeFromVirtualAlbum(id1, listOf("/b.jpg"))
        assertEquals(setOf("/a.jpg", "/c.jpg"), db.virtualAlbumItems(id1))

        db.deleteVirtualAlbum(id1)
        assertEquals(listOf(VirtualAlbum(id2, "Family", 0)), db.virtualAlbums())
        assertTrue(db.virtualAlbumItems(id1).isEmpty())
    }

    @Test
    fun duplicateAlbumNameIsRejected() {
        val db = open()
        db.createVirtualAlbum("Trips")
        try {
            db.createVirtualAlbum("Trips")
            fail("Duplicate album name should fail")
        } catch (_: Exception) {
        }
    }

    @Test
    fun photoCacheRoundTripAndVersionGating() {
        val db = open()
        assertNull(db.loadPhotoCache())

        val photos = listOf(
            PhotoItem("/a.jpg", "a.jpg", "", 100, 1000, false, dateTakenMs = 900, aspectRatio = 1.5),
            PhotoItem("/b.mp4", "b.mp4", "Trip", 200, 2000, true, dateTakenMs = null, aspectRatio = 0.75),
        )
        db.savePhotoCache(photos)

        assertEquals(photos, db.loadPhotoCache())
        assertTrue(db.loadPhotoCacheEntries()!!.all { it.valid })

        // Rewrite with cache version 0: ratio and date must be ignored, as in Flutter.
        db.savePhotoCache(photos)
        db.db().execSQL("UPDATE photo_cache SET ratio_version = 0, date_version = 0, aspect_ratio = 2.0")
        val loaded = db.loadPhotoCache()!!
        assertTrue(loaded.all { it.aspectRatio == 1.0 && it.dateTakenMs == null })
        assertTrue(db.loadPhotoCacheEntries()!!.none { it.valid })
    }

    @Test
    fun dateOverridesSetReplaceRemove() {
        val db = open()
        db.setDateOverride("/a.jpg", 1234L)
        db.setDateOverride("/a.jpg", 5678L)
        db.setDateOverride("/b.jpg", 100L)

        assertEquals(mapOf("/a.jpg" to 5678L, "/b.jpg" to 100L), db.dateOverrides())
        db.setDateOverride("/a.jpg", null)
        assertEquals(mapOf("/b.jpg" to 100L), db.dateOverrides())
    }

    @Test
    fun rotationOverridesMatchDartModulo() {
        val db = open()
        db.setRotationOverride("/a.jpg", 1)
        db.setRotationOverride("/b.jpg", 3)
        db.setRotationOverride("/c.jpg", -1)
        db.setRotationOverride("/d.jpg", 4)
        db.setRotationOverride("/e.jpg", null)

        val map = db.rotationOverrides()
        assertEquals(1, map["/a.jpg"])
        assertEquals(3, map["/b.jpg"])
        assertEquals(3, map["/c.jpg"])
        assertFalse(map.containsKey("/d.jpg"))
        assertFalse(map.containsKey("/e.jpg"))
    }

    @Test
    fun trashItemsOrderedByDeletedAtDescending() {
        val db = open()
        db.addTrashItems(
            listOf(
                TrashEntry("/lib/.trash/a.jpg", "/lib/a.jpg", 100L),
                TrashEntry("/lib/.trash/b.jpg", "/lib/b.jpg", 300L),
                TrashEntry("/lib/.trash/c.jpg", "/lib/c.jpg", 200L),
            ),
        )

        assertEquals(
            listOf("/lib/.trash/b.jpg", "/lib/.trash/c.jpg", "/lib/.trash/a.jpg"),
            db.trashItems().map { it.trashedPath },
        )
        db.removeTrashItems(listOf("/lib/.trash/b.jpg"))
        assertEquals(2, db.trashItems().size)
    }

    @Test
    fun removeMissingPathsCleansAllTables() {
        val db = open()
        val album = db.createVirtualAlbum("Trips")
        db.addFavorite("/gone.jpg", 1L)
        db.addFavorite("/keep.jpg", 2L)
        db.saveNotes("/gone.jpg", listOf("t"), "c")
        db.setDateOverride("/gone.jpg", 5L)
        db.addToVirtualAlbum(album, listOf("/gone.jpg", "/keep.jpg"))
        db.savePhotoCache(
            listOf(
                PhotoItem("/gone.jpg", "gone.jpg", "", 1, 1, false),
                PhotoItem("/keep.jpg", "keep.jpg", "", 1, 1, false),
            ),
        )

        db.removeMissingPaths(listOf("/gone.jpg"))

        assertEquals(setOf("/keep.jpg"), db.favoritePaths())
        assertFalse(db.allNotes().containsKey("/gone.jpg"))
        assertFalse(db.dateOverrides().containsKey("/gone.jpg"))
        assertEquals(setOf("/keep.jpg"), db.virtualAlbumItems(album))
        assertEquals(listOf("/keep.jpg"), db.loadPhotoCache()!!.map { it.path })
    }

    @Test
    fun migratesVersion1DatabaseAndKeepsData() {
        val raw = SQLiteDatabase.openOrCreateDatabase(dbFile, null)
        raw.execSQL("CREATE TABLE favorites (path TEXT PRIMARY KEY, added_at INTEGER NOT NULL)")
        raw.execSQL("INSERT INTO favorites VALUES ('/old.jpg', 123)")
        raw.version = 1
        raw.close()

        val db = open()
        val appDb = db.db()

        assertEquals(9, appDb.version)
        assertEquals(
            setOf(
                "favorites", "notes", "virtual_albums", "virtual_album_items", "photo_cache",
                "date_overrides", "trash", "rotation_overrides",
            ),
            tableNames(appDb),
        )
        assertEquals(setOf("/old.jpg"), db.favoritePaths())
        val cacheColumns = tableInfo(appDb, "photo_cache").map { it.substringBefore('|') }
        assertTrue(cacheColumns.containsAll(listOf("aspect_ratio", "date_taken", "ratio_version", "date_version")))
    }

    @Test
    fun migratesVersion8DatabaseTo9() {
        val raw = SQLiteDatabase.openOrCreateDatabase(dbFile, null)
        val version8Sql = Regex(",\\s*date_version INTEGER NOT NULL DEFAULT 0")
        for (sql in schemaStatements()) {
            raw.execSQL(sql.replace(version8Sql, ""))
        }
        raw.execSQL(
            "INSERT INTO photo_cache (path, name, album, size_bytes, modified_at, is_video, aspect_ratio, date_taken, ratio_version) " +
                "VALUES ('/a.jpg', 'a.jpg', '', 10, 20, 0, 1.5, 999, 2)",
        )
        raw.version = 8
        raw.close()

        val db = open()
        val appDb = db.db()

        assertEquals(9, appDb.version)
        val columns = tableInfo(appDb, "photo_cache").map { it.substringBefore('|') }
        assertTrue(columns.contains("date_version"))
        val cached = db.loadPhotoCache()!!.single()
        assertEquals("/a.jpg", cached.path)
        assertNull(cached.dateTakenMs)
    }

    @Test
    fun refusesNewerSchemaWithoutChangingData() {
        val raw = createRawFlutterDb(version = 10)
        raw.execSQL("INSERT INTO favorites VALUES ('/keep.jpg', 1)")
        raw.close()

        try {
            open().db()
            fail("Schema version 10 must be refused")
        } catch (e: UnsupportedSchemaException) {
            assertTrue(e.message!!.contains("10"))
        }

        database?.close()
        val check = SQLiteDatabase.openDatabase(dbFile.path, null, SQLiteDatabase.OPEN_READONLY)
        try {
            assertEquals(10, check.version)
            check.rawQuery("SELECT path FROM favorites", null).use { c ->
                assertTrue(c.moveToFirst())
                assertEquals("/keep.jpg", c.getString(0))
            }
        } finally {
            check.close()
        }
    }

    @Test
    fun readsAndWritesFlutterCreatedDatabase() {
        val raw = createRawFlutterDb()
        raw.execSQL("INSERT INTO favorites VALUES ('/a.jpg', 111)")
        raw.execSQL("INSERT INTO notes VALUES ('/a.jpg', 'beach,summer', 'hello')")
        raw.execSQL("INSERT INTO virtual_albums (name) VALUES ('Trips')")
        raw.execSQL("INSERT INTO virtual_album_items VALUES (1, '/a.jpg')")
        raw.execSQL(
            "INSERT INTO photo_cache (path, name, album, size_bytes, modified_at, is_video, aspect_ratio, date_taken, ratio_version, date_version) " +
                "VALUES ('/a.jpg', 'a.jpg', 'Trip', 500, 1000, 0, 1.5, 900, 2, 2)",
        )
        raw.execSQL("INSERT INTO date_overrides VALUES ('/a.jpg', 777)")
        raw.execSQL("INSERT INTO trash VALUES ('/lib/.trash/old.jpg', '/lib/old.jpg', 50)")
        raw.execSQL("INSERT INTO rotation_overrides VALUES ('/a.jpg', 1)")
        raw.close()

        val db = open()
        assertEquals(setOf("/a.jpg"), db.favoritePaths())
        assertEquals(listOf("beach", "summer"), db.allNotes()["/a.jpg"]!!.tags)
        assertEquals("Trips", db.virtualAlbums().single().name)
        assertEquals(setOf("/a.jpg"), db.virtualAlbumItems(1))
        val cached = db.loadPhotoCache()!!.single()
        assertEquals(1.5, cached.aspectRatio, 0.0001)
        assertEquals(900L, cached.dateTakenMs)
        assertEquals("Trip", cached.album)
        assertEquals(777L, db.dateOverrides()["/a.jpg"])
        assertEquals("/lib/old.jpg", db.trashItems().single().originalPath)
        assertEquals(1, db.rotationOverrides()["/a.jpg"])

        db.addFavorite("/new.jpg", 222L)
        db.close()

        val check = SQLiteDatabase.openDatabase(dbFile.path, null, SQLiteDatabase.OPEN_READONLY)
        try {
            assertNotNull(check)
            assertEquals(9, check.version)
        } finally {
            check.close()
        }
    }
}
