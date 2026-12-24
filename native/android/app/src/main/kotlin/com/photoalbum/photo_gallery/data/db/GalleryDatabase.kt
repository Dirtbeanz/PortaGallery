package com.photoalbum.photo_gallery.data.db

import android.content.ContentValues
import android.database.sqlite.SQLiteDatabase
import com.photoalbum.photo_gallery.AppFiles
import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File

/** Thrown when photo_gallery.db has a schema newer than this app knows. */
class UnsupportedSchemaException(version: Int) : RuntimeException(
    "Database schema version $version is newer than supported version ${AppFiles.SCHEMA_VERSION}. " +
        "Update the app before you use this library.",
)

data class PhotoNote(val tags: List<String>, val comment: String)

data class VirtualAlbum(val id: Long, val name: String, val count: Int)

data class TrashEntry(val trashedPath: String, val originalPath: String, val deletedAtMs: Long)

data class CachedPhotoEntry(val photo: PhotoItem, val valid: Boolean)

/**
 * SQLite layer for photo_gallery.db (schema version 9).
 * Opens the Flutter database in place and applies the Flutter migrations.
 * Methods mirror the Flutter DatabaseService.
 */
class GalleryDatabase(private val dbFile: File) {
    private var database: SQLiteDatabase? = null

    @Synchronized
    fun db(): SQLiteDatabase {
        database?.let { return it }
        val parent = dbFile.absoluteFile.parentFile
        if (parent != null && !parent.isDirectory) parent.mkdirs()

        val opened = SQLiteDatabase.openDatabase(
            dbFile.absolutePath,
            null,
            SQLiteDatabase.OPEN_READWRITE or SQLiteDatabase.CREATE_IF_NECESSARY,
        )
        try {
            val version = opened.version
            when {
                version > AppFiles.SCHEMA_VERSION -> throw UnsupportedSchemaException(version)
                version == 0 -> opened.inTransaction {
                    SchemaV9.create(opened)
                    opened.version = AppFiles.SCHEMA_VERSION
                }
                version < AppFiles.SCHEMA_VERSION -> opened.inTransaction {
                    SchemaV9.migrate(opened, version)
                    opened.version = AppFiles.SCHEMA_VERSION
                }
            }
        } catch (e: Exception) {
            opened.close()
            throw e
        }
        database = opened
        return opened
    }

    @Synchronized
    fun close() {
        database?.close()
        database = null
    }

    // ---- Favorites ----

    fun addFavorite(path: String, addedAtMs: Long = System.currentTimeMillis()) {
        val values = ContentValues().apply {
            put("path", path)
            put("added_at", addedAtMs)
        }
        db().insertWithOnConflict("favorites", null, values, SQLiteDatabase.CONFLICT_REPLACE)
    }

    fun removeFavorite(path: String) {
        db().delete("favorites", "path = ?", arrayOf(path))
    }

    fun favoritePaths(): Set<String> {
        val out = linkedSetOf<String>()
        db().query("favorites", arrayOf("path"), null, null, null, null, null).use { c ->
            while (c.moveToNext()) out.add(c.getString(0))
        }
        return out
    }

    // ---- Notes ----

    fun saveNotes(path: String, tags: List<String>, comment: String) {
        val values = ContentValues().apply {
            put("path", path)
            put("tags", tags.joinToString(","))
            put("comment", comment.trim())
        }
        db().insertWithOnConflict("notes", null, values, SQLiteDatabase.CONFLICT_REPLACE)
    }

    fun allNotes(): Map<String, PhotoNote> {
        val out = linkedMapOf<String, PhotoNote>()
        db().query("notes", arrayOf("path", "tags", "comment"), null, null, null, null, null)
            .use { c ->
                while (c.moveToNext()) {
                    val rawTags = c.getString(1) ?: ""
                    val tags = rawTags.trim().split(',').map { it.trim() }.filter { it.isNotEmpty() }
                    out[c.getString(0)] = PhotoNote(tags = tags, comment = (c.getString(2) ?: "").trim())
                }
            }
        return out
    }

    fun removeNotes(path: String) {
        db().delete("notes", "path = ?", arrayOf(path))
    }

    // ---- Virtual albums ----

    fun createVirtualAlbum(name: String): Long {
        val values = ContentValues().apply { put("name", name) }
        return db().insertOrThrow("virtual_albums", null, values)
    }

    fun renameVirtualAlbum(id: Long, name: String) {
        val values = ContentValues().apply { put("name", name) }
        db().update("virtual_albums", values, "id = ?", arrayOf(id.toString()))
    }

    fun deleteVirtualAlbum(id: Long) {
        val d = db()
        d.inTransaction {
            d.delete("virtual_album_items", "album_id = ?", arrayOf(id.toString()))
            d.delete("virtual_albums", "id = ?", arrayOf(id.toString()))
        }
    }

    fun addToVirtualAlbum(albumId: Long, paths: List<String>) {
        val d = db()
        d.inTransaction {
            for (path in paths) {
                val values = ContentValues().apply {
                    put("album_id", albumId)
                    put("path", path)
                }
                d.insertWithOnConflict(
                    "virtual_album_items", null, values, SQLiteDatabase.CONFLICT_REPLACE,
                )
            }
        }
    }

    fun removeFromVirtualAlbum(albumId: Long, paths: List<String>) {
        val d = db()
        d.inTransaction {
            for (path in paths) {
                d.delete(
                    "virtual_album_items",
                    "album_id = ? AND path = ?",
                    arrayOf(albumId.toString(), path),
                )
            }
        }
    }

    fun virtualAlbums(): List<VirtualAlbum> {
        val out = mutableListOf<VirtualAlbum>()
        db().rawQuery(
            "SELECT a.id, a.name, " +
                "(SELECT COUNT(*) FROM virtual_album_items i WHERE i.album_id = a.id) " +
                "FROM virtual_albums a ORDER BY a.id",
            null,
        ).use { c ->
            while (c.moveToNext()) {
                out.add(VirtualAlbum(id = c.getLong(0), name = c.getString(1), count = c.getInt(2)))
            }
        }
        return out
    }

    fun virtualAlbumItems(albumId: Long): Set<String> {
        val out = linkedSetOf<String>()
        db().query(
            "virtual_album_items", arrayOf("path"), "album_id = ?",
            arrayOf(albumId.toString()), null, null, null,
        ).use { c ->
            while (c.moveToNext()) out.add(c.getString(0))
        }
        return out
    }

    // ---- Photo cache ----

    fun savePhotoCache(photos: List<PhotoItem>) {
        val d = db()
        d.inTransaction {
            d.delete("photo_cache", null, null)
            for (photo in photos) {
                val values = ContentValues().apply {
                    put("path", photo.path)
                    put("name", photo.name)
                    put("album", photo.album)
                    put("size_bytes", photo.sizeBytes)
                    put("modified_at", photo.modifiedAtMs)
                    put("is_video", if (photo.isVideo) 1 else 0)
                    put("aspect_ratio", photo.aspectRatio)
                    if (photo.dateTakenMs != null) put("date_taken", photo.dateTakenMs) else putNull("date_taken")
                    put("ratio_version", CACHE_VERSION)
                    put("date_version", CACHE_VERSION)
                }
                d.insertWithOnConflict("photo_cache", null, values, SQLiteDatabase.CONFLICT_REPLACE)
            }
        }
    }

    /** Returns null when the cache is empty, as in the Flutter app. */
    fun loadPhotoCache(): List<PhotoItem>? = loadPhotoCacheEntries()?.map { it.photo }

    /**
     * Cache rows plus whether both metadata versions are current. Unchanged
     * rows with [CachedPhotoEntry.valid] true can be reused without reading
     * the file again.
     */
    fun loadPhotoCacheEntries(): List<CachedPhotoEntry>? {
        val out = mutableListOf<CachedPhotoEntry>()
        db().query(
            "photo_cache",
            arrayOf(
                "path", "name", "album", "size_bytes", "modified_at", "is_video",
                "aspect_ratio", "ratio_version", "date_taken", "date_version",
            ),
            null, null, null, null, null,
        ).use { c ->
            while (c.moveToNext()) {
                val ratioVersion = if (c.isNull(7)) 0 else c.getInt(7)
                val ratioRaw = if (c.isNull(6)) 0.0 else c.getDouble(6)
                val ratioValid = ratioVersion >= CACHE_VERSION && ratioRaw > 0
                val ratio = if (ratioValid) ratioRaw else 1.0
                val dateVersion = if (c.isNull(9)) 0 else c.getInt(9)
                val dateRaw = if (c.isNull(8)) null else c.getLong(8)
                val dateTaken = if (dateVersion >= CACHE_VERSION && dateRaw != null && dateRaw > 0) {
                    dateRaw
                } else {
                    null
                }
                out.add(
                    CachedPhotoEntry(
                        PhotoItem(
                            path = c.getString(0),
                            name = c.getString(1),
                            album = c.getString(2),
                            sizeBytes = c.getLong(3),
                            modifiedAtMs = c.getLong(4),
                            isVideo = c.getInt(5) == 1,
                            dateTakenMs = dateTaken,
                            aspectRatio = ratio,
                        ),
                        valid = ratioValid && dateVersion >= CACHE_VERSION,
                    ),
                )
            }
        }
        return out.ifEmpty { null }
    }

    /**
     * Moves metadata rows to new paths after a file move or rename, so
     * favorites, notes, dates, rotations and collections stay with the file.
     */
    fun migratePaths(moves: Map<String, String>) {
        if (moves.isEmpty()) return
        val d = db()
        d.inTransaction {
            for ((oldPath, newPath) in moves) {
                if (oldPath == newPath || oldPath.isEmpty() || newPath.isEmpty()) continue
                movePathRows(d, "favorites", "path, added_at", "path", oldPath, newPath)
                movePathRows(d, "notes", "path, tags, comment", "path", oldPath, newPath)
                movePathRows(d, "date_overrides", "path, date_taken", "path", oldPath, newPath)
                movePathRows(d, "rotation_overrides", "path, quarter_turns", "path", oldPath, newPath)
                moveAlbumItems(d, oldPath, newPath)
            }
        }
    }

    private fun movePathRows(
        d: SQLiteDatabase,
        table: String,
        columns: String,
        keyColumn: String,
        oldPath: String,
        newPath: String,
    ) {
        val select = columns.split(',').joinToString(", ") { it.trim() }
        val values = "?, " + select.substringAfter(", ")
        d.execSQL(
            "INSERT OR REPLACE INTO $table ($select) SELECT $values FROM $table WHERE $keyColumn = ?",
            arrayOf(newPath, oldPath),
        )
        d.delete(table, "$keyColumn = ?", arrayOf(oldPath))
    }

    private fun moveAlbumItems(d: SQLiteDatabase, oldPath: String, newPath: String) {
        d.execSQL(
            "INSERT OR REPLACE INTO virtual_album_items (album_id, path) " +
                "SELECT album_id, ? FROM virtual_album_items WHERE path = ?",
            arrayOf(newPath, oldPath),
        )
        d.delete("virtual_album_items", "path = ?", arrayOf(oldPath))
    }

    /** Removes rows for paths that no longer exist on disk. */
    fun removeMissingPaths(missingPaths: List<String>) {
        val d = db()
        d.inTransaction {
            for (path in missingPaths) {
                d.delete("favorites", "path = ?", arrayOf(path))
                d.delete("notes", "path = ?", arrayOf(path))
                d.delete("date_overrides", "path = ?", arrayOf(path))
                d.delete("virtual_album_items", "path = ?", arrayOf(path))
                d.delete("photo_cache", "path = ?", arrayOf(path))
            }
        }
    }

    // ---- Date overrides ----

    fun setDateOverride(path: String, dateMs: Long?) {
        if (dateMs == null) {
            db().delete("date_overrides", "path = ?", arrayOf(path))
            return
        }
        val values = ContentValues().apply {
            put("path", path)
            put("date_taken", dateMs)
        }
        db().insertWithOnConflict("date_overrides", null, values, SQLiteDatabase.CONFLICT_REPLACE)
    }

    fun dateOverrides(): Map<String, Long> {
        val out = linkedMapOf<String, Long>()
        db().query("date_overrides", arrayOf("path", "date_taken"), null, null, null, null, null)
            .use { c ->
                while (c.moveToNext()) out[c.getString(0)] = c.getLong(1)
            }
        return out
    }

    // ---- Rotation overrides ----

    /** [quarterTurns] 0 or null removes the override, as in Flutter. */
    fun setRotationOverride(path: String, quarterTurns: Int?) {
        val turns = Math.floorMod(quarterTurns ?: 0, 4)
        if (turns == 0) {
            db().delete("rotation_overrides", "path = ?", arrayOf(path))
            return
        }
        val values = ContentValues().apply {
            put("path", path)
            put("quarter_turns", turns)
        }
        db().insertWithOnConflict(
            "rotation_overrides", null, values, SQLiteDatabase.CONFLICT_REPLACE,
        )
    }

    fun rotationOverrides(): Map<String, Int> {
        val out = linkedMapOf<String, Int>()
        db().query("rotation_overrides", arrayOf("path", "quarter_turns"), null, null, null, null, null)
            .use { c ->
                while (c.moveToNext()) out[c.getString(0)] = c.getInt(1)
            }
        return out
    }

    // ---- Trash ----

    fun addTrashItems(items: List<TrashEntry>) {
        val d = db()
        d.inTransaction {
            for (item in items) {
                val values = ContentValues().apply {
                    put("trashed_path", item.trashedPath)
                    put("original_path", item.originalPath)
                    put("deleted_at", item.deletedAtMs)
                }
                d.insertWithOnConflict("trash", null, values, SQLiteDatabase.CONFLICT_REPLACE)
            }
        }
    }

    fun removeTrashItems(trashedPaths: List<String>) {
        val d = db()
        d.inTransaction {
            for (path in trashedPaths) {
                d.delete("trash", "trashed_path = ?", arrayOf(path))
            }
        }
    }

    fun trashItems(): List<TrashEntry> {
        val out = mutableListOf<TrashEntry>()
        db().query(
            "trash", arrayOf("trashed_path", "original_path", "deleted_at"),
            null, null, null, null, "deleted_at DESC",
        ).use { c ->
            while (c.moveToNext()) {
                out.add(TrashEntry(c.getString(0), c.getString(1), c.getLong(2)))
            }
        }
        return out
    }

    private inline fun <T> SQLiteDatabase.inTransaction(block: () -> T): T {
        beginTransaction()
        try {
            val result = block()
            setTransactionSuccessful()
            return result
        } finally {
            endTransaction()
        }
    }

    companion object {
        const val CACHE_VERSION = 2
    }
}
