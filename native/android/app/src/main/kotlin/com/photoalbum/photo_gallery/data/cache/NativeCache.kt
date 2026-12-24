package com.photoalbum.photo_gallery.data.cache

import android.content.ContentValues
import android.database.sqlite.SQLiteDatabase
import java.io.File

/** One native-only cache row, keyed by kind and path. */
data class NativeCacheEntry(val sizeBytes: Long, val modifiedAtMs: Long, val value: String)

/**
 * Android copy of the Linux native_cache.db sidecar. It records GPS points for
 * the map so later map opens do not read every photo file again. Rows are valid
 * only while size and modified time match.
 */
class NativeCache(private val file: File) {
    private var db: SQLiteDatabase? = null
    private var closed = false

    @Synchronized
    private fun open(): SQLiteDatabase? {
        if (closed) return null
        db?.let { if (it.isOpen) return it }
        file.parentFile?.takeIf { !it.exists() }?.mkdirs()
        val opened = SQLiteDatabase.openOrCreateDatabase(file, null)
        opened.execSQL(
            "CREATE TABLE IF NOT EXISTS cache (" +
                "kind TEXT NOT NULL, path TEXT NOT NULL, " +
                "size_bytes INTEGER NOT NULL, modified_at INTEGER NOT NULL, " +
                "value TEXT NOT NULL, PRIMARY KEY (kind, path))",
        )
        db = opened
        return opened
    }

    @Synchronized
    fun load(kind: String): Map<String, NativeCacheEntry> {
        val database = try {
            open()
        } catch (_: Exception) {
            null
        } ?: return emptyMap()
        val out = HashMap<String, NativeCacheEntry>()
        try {
            database.rawQuery(
                "SELECT path, size_bytes, modified_at, value FROM cache WHERE kind = ?",
                arrayOf(kind),
            ).use { cursor ->
                val pathIndex = cursor.getColumnIndexOrThrow("path")
                val sizeIndex = cursor.getColumnIndexOrThrow("size_bytes")
                val modifiedIndex = cursor.getColumnIndexOrThrow("modified_at")
                val valueIndex = cursor.getColumnIndexOrThrow("value")
                while (cursor.moveToNext()) {
                    out[cursor.getString(pathIndex)] = NativeCacheEntry(
                        cursor.getLong(sizeIndex),
                        cursor.getLong(modifiedIndex),
                        cursor.getString(valueIndex),
                    )
                }
            }
        } catch (_: Exception) {
            return emptyMap()
        }
        return out
    }

    @Synchronized
    fun putMany(kind: String, rows: List<Pair<String, NativeCacheEntry>>): Boolean {
        if (rows.isEmpty()) return true
        val database = try {
            open()
        } catch (_: Exception) {
            null
        } ?: return false
        var ok = true
        database.beginTransaction()
        try {
            for ((path, entry) in rows) {
                val values = ContentValues().apply {
                    put("kind", kind)
                    put("path", path)
                    put("size_bytes", entry.sizeBytes)
                    put("modified_at", entry.modifiedAtMs)
                    put("value", entry.value)
                }
                database.insertWithOnConflict("cache", null, values, SQLiteDatabase.CONFLICT_REPLACE)
            }
            database.setTransactionSuccessful()
        } catch (_: Exception) {
            ok = false
        } finally {
            try {
                database.endTransaction()
            } catch (_: Exception) {
            }
        }
        return ok
    }

    @Synchronized
    fun close() {
        closed = true
        try {
            db?.close()
        } catch (_: Exception) {
        }
        db = null
    }
}
