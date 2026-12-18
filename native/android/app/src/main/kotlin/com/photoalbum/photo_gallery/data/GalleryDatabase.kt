package com.photoalbum.photo_gallery.data

import android.content.Context
import android.database.sqlite.SQLiteDatabase
import java.io.File

/**
 * Opens the shared photo_gallery.db directly. The schema matches the Flutter
 * app (user_version 9), so metadata can be reused by the native app.
 */
class GalleryDatabase(context: Context) {
    private val databaseFile = File(context.filesDir, "photo_gallery.db")
    private var database: SQLiteDatabase? = null

    private fun open(): SQLiteDatabase {
        val existing = database
        if (existing != null && existing.isOpen) return existing

        val db = SQLiteDatabase.openOrCreateDatabase(databaseFile, null)
        if (db.version < SCHEMA_VERSION) {
            db.beginTransaction()
            try {
                for (statement in CREATE_TABLES) {
                    db.execSQL(statement)
                }
                ensureColumn(
                    db,
                    "photo_cache",
                    "aspect_ratio",
                    "REAL NOT NULL DEFAULT 1.0",
                )
                ensureColumn(db, "photo_cache", "date_taken", "INTEGER")
                ensureColumn(
                    db,
                    "photo_cache",
                    "ratio_version",
                    "INTEGER NOT NULL DEFAULT 0",
                )
                ensureColumn(
                    db,
                    "photo_cache",
                    "date_version",
                    "INTEGER NOT NULL DEFAULT 0",
                )
                db.version = SCHEMA_VERSION
                db.setTransactionSuccessful()
            } finally {
                db.endTransaction()
            }
        }
        for (statement in CREATE_INDEXES) {
            db.execSQL(statement)
        }
        database = db
        return db
    }

    private fun ensureColumn(
        db: SQLiteDatabase,
        table: String,
        column: String,
        definition: String,
    ) {
        var found = false
        db.rawQuery("PRAGMA table_info($table)", null).use { cursor ->
            val nameIndex = cursor.getColumnIndex("name")
            while (cursor.moveToNext()) {
                if (nameIndex >= 0 && cursor.getString(nameIndex) == column) {
                    found = true
                    break
                }
            }
        }
        if (!found) {
            db.execSQL("ALTER TABLE $table ADD COLUMN $column $definition")
        }
    }

    @Synchronized
    fun replacePhotoCache(photos: List<Photo>) {
        val db = open()
        db.beginTransaction()
        try {
            db.delete("photo_cache", null, null)
            val statement = db.compileStatement(
                """
                INSERT OR REPLACE INTO photo_cache (
                    path, name, album, size_bytes, modified_at, is_video,
                    aspect_ratio, date_taken, ratio_version, date_version
                ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                """.trimIndent()
            )
            try {
                for (photo in photos) {
                    statement.clearBindings()
                    statement.bindString(1, photo.path)
                    statement.bindString(2, photo.name)
                    statement.bindString(3, photo.album)
                    statement.bindLong(4, photo.sizeBytes)
                    statement.bindLong(5, photo.modifiedAt)
                    statement.bindLong(6, if (photo.isVideo) 1L else 0L)
                    statement.bindDouble(7, photo.aspectRatio)
                    val date = photo.exifDateTaken
                    if (date == null) statement.bindNull(8) else statement.bindLong(8, date)
                    statement.bindLong(9, 2L)
                    statement.bindLong(10, 2L)
                    statement.executeInsert()
                }
            } finally {
                statement.close()
            }
            db.setTransactionSuccessful()
        } finally {
            db.endTransaction()
        }
    }

    @Synchronized
    fun loadPhotoCache(rootPath: String): List<Photo> {
        val db = open()
        val root = normalizeRoot(rootPath)
        val prefix = if (root.endsWith(File.separator)) root else root + File.separator
        val result = ArrayList<Photo>()
        db.query(
            "photo_cache",
            arrayOf(
                "path", "name", "album", "size_bytes", "modified_at",
                "is_video", "aspect_ratio", "date_taken", "ratio_version",
                "date_version",
            ),
            null,
            null,
            null,
            null,
            "modified_at DESC",
        ).use { cursor ->
            while (cursor.moveToNext()) {
                val path = cursor.getString(0)
                if (path != root && !path.startsWith(prefix)) continue
                val ratioRaw = cursor.getDouble(6)
                val ratioVersion = cursor.getInt(8)
                val aspectRatio =
                    if (ratioVersion >= 2 && ratioRaw > 0.0 && ratioRaw.isFinite()) {
                        ratioRaw
                    } else {
                        1.0
                    }
                val dateRaw = if (cursor.isNull(7)) null else cursor.getLong(7)
                val dateVersion = cursor.getInt(9)
                val dateTaken =
                    if (dateVersion >= 2 && dateRaw != null && dateRaw > 0L) {
                        dateRaw
                    } else {
                        null
                    }
                result.add(
                    Photo(
                        path = path,
                        name = cursor.getString(1),
                        album = cursor.getString(2),
                        sizeBytes = cursor.getLong(3),
                        modifiedAt = cursor.getLong(4),
                        isVideo = cursor.getInt(5) == 1,
                        aspectRatio = aspectRatio,
                        dateTaken = dateTaken,
                        exifDateTaken = dateTaken,
                    )
                )
            }
        }
        return result
    }

    @Synchronized
    fun loadFavorites(): Set<String> {
        val db = open()
        val result = HashSet<String>()
        db.query("favorites", arrayOf("path"), null, null, null, null, null).use { cursor ->
            while (cursor.moveToNext()) {
                cursor.getString(0)?.let { result.add(it) }
            }
        }
        return result
    }

    @Synchronized
    fun loadNotes(): Map<String, PhotoNotes> {
        val db = open()
        val result = HashMap<String, PhotoNotes>()
        db.query("notes", arrayOf("path", "tags", "comment"), null, null, null, null, null).use { cursor ->
            while (cursor.moveToNext()) {
                val path = cursor.getString(0) ?: continue
                val rawTags = cursor.getString(1) ?: ""
                val tags = rawTags.split(',')
                    .map { it.trim() }
                    .filter { it.isNotEmpty() }
                val comment = (cursor.getString(2) ?: "").trim()
                result[path] = PhotoNotes(tags = tags, comment = comment)
            }
        }
        return result
    }

    @Synchronized
    fun loadDateOverrides(): Map<String, Long> {
        val db = open()
        val result = HashMap<String, Long>()
        db.query("date_overrides", arrayOf("path", "date_taken"), null, null, null, null, null).use { cursor ->
            while (cursor.moveToNext()) {
                val path = cursor.getString(0) ?: continue
                result[path] = cursor.getLong(1)
            }
        }
        return result
    }

    @Synchronized
    fun loadRotationOverrides(): Map<String, Int> {
        val db = open()
        val result = HashMap<String, Int>()
        db.query("rotation_overrides", arrayOf("path", "quarter_turns"), null, null, null, null, null).use { cursor ->
            while (cursor.moveToNext()) {
                val path = cursor.getString(0) ?: continue
                result[path] = cursor.getInt(1)
            }
        }
        return result
    }

    @Synchronized
    fun setFavorite(path: String, favorite: Boolean) {
        val db = open()
        if (favorite) {
            db.execSQL(
                "INSERT OR REPLACE INTO favorites (path, added_at) VALUES (?, ?)",
                arrayOf<Any>(path, System.currentTimeMillis()),
            )
        } else {
            db.delete("favorites", "path = ?", arrayOf(path))
        }
    }

    @Synchronized
    fun saveNotes(path: String, tags: List<String>, comment: String) {
        val db = open()
        val cleanTags = tags.map { it.trim() }.filter { it.isNotEmpty() }
        val cleanComment = comment.trim()
        if (cleanTags.isEmpty() && cleanComment.isEmpty()) {
            db.delete("notes", "path = ?", arrayOf(path))
            return
        }
        db.execSQL(
            "INSERT OR REPLACE INTO notes (path, tags, comment) VALUES (?, ?, ?)",
            arrayOf<Any>(path, cleanTags.joinToString(","), cleanComment),
        )
    }

    @Synchronized
    fun setDateOverride(path: String, dateMillis: Long?) {
        val db = open()
        if (dateMillis == null) {
            db.delete("date_overrides", "path = ?", arrayOf(path))
            return
        }
        db.execSQL(
            "INSERT OR REPLACE INTO date_overrides (path, date_taken) VALUES (?, ?)",
            arrayOf<Any>(path, dateMillis),
        )
    }

    @Synchronized
    fun setRotationOverride(path: String, quarterTurns: Int) {
        val db = open()
        val turns = ((quarterTurns % 4) + 4) % 4
        if (turns == 0) {
            db.delete("rotation_overrides", "path = ?", arrayOf(path))
            return
        }
        db.execSQL(
            "INSERT OR REPLACE INTO rotation_overrides (path, quarter_turns) VALUES (?, ?)",
            arrayOf<Any>(path, turns),
        )
    }

    private fun normalizeRoot(rootPath: String): String {
        val absolute = File(rootPath).absolutePath
        return if (absolute.length > 1) absolute.trimEnd('/') else absolute
    }

    companion object {
        const val SCHEMA_VERSION = 9

        private val CREATE_TABLES = listOf(
            """
            CREATE TABLE IF NOT EXISTS favorites (
                path TEXT PRIMARY KEY,
                added_at INTEGER NOT NULL
            )
            """.trimIndent(),
            """
            CREATE TABLE IF NOT EXISTS notes (
                path TEXT PRIMARY KEY,
                tags TEXT NOT NULL DEFAULT '',
                comment TEXT NOT NULL DEFAULT ''
            )
            """.trimIndent(),
            """
            CREATE TABLE IF NOT EXISTS virtual_albums (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                name TEXT NOT NULL UNIQUE
            )
            """.trimIndent(),
            """
            CREATE TABLE IF NOT EXISTS virtual_album_items (
                album_id INTEGER NOT NULL,
                path TEXT NOT NULL,
                PRIMARY KEY (album_id, path)
            )
            """.trimIndent(),
            """
            CREATE TABLE IF NOT EXISTS photo_cache (
                path TEXT PRIMARY KEY,
                name TEXT NOT NULL,
                album TEXT NOT NULL,
                size_bytes INTEGER NOT NULL,
                modified_at INTEGER NOT NULL,
                is_video INTEGER NOT NULL,
                aspect_ratio REAL NOT NULL DEFAULT 1.0,
                date_taken INTEGER,
                ratio_version INTEGER NOT NULL DEFAULT 0,
                date_version INTEGER NOT NULL DEFAULT 0
            )
            """.trimIndent(),
            """
            CREATE TABLE IF NOT EXISTS date_overrides (
                path TEXT PRIMARY KEY,
                date_taken INTEGER NOT NULL
            )
            """.trimIndent(),
            """
            CREATE TABLE IF NOT EXISTS trash (
                trashed_path TEXT PRIMARY KEY,
                original_path TEXT NOT NULL,
                deleted_at INTEGER NOT NULL
            )
            """.trimIndent(),
            """
            CREATE TABLE IF NOT EXISTS rotation_overrides (
                path TEXT PRIMARY KEY,
                quarter_turns INTEGER NOT NULL
            )
            """.trimIndent(),
        )

        private val CREATE_INDEXES = listOf(
            "CREATE INDEX IF NOT EXISTS idx_photo_cache_modified_at ON photo_cache(modified_at DESC)",
            "CREATE INDEX IF NOT EXISTS idx_photo_cache_album ON photo_cache(album)",
            "CREATE INDEX IF NOT EXISTS idx_virtual_album_items_path ON virtual_album_items(path)",
            "CREATE INDEX IF NOT EXISTS idx_trash_original_path ON trash(original_path)",
        )
    }
}
