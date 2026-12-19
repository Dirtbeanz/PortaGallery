package com.photoalbum.photo_gallery.data.db

import android.database.sqlite.SQLiteDatabase

/**
 * Frozen schema version 9. Must match Flutter database_service.dart and
 * native/docs/schema-v9.sql. Do not change without a version bump.
 */
object SchemaV9 {
    val CREATE_STATEMENTS: List<String> = listOf(
        """
        CREATE TABLE favorites (
          path TEXT PRIMARY KEY,
          added_at INTEGER NOT NULL
        )
        """.trimIndent(),
        """
        CREATE TABLE notes (
          path TEXT PRIMARY KEY,
          tags TEXT NOT NULL DEFAULT '',
          comment TEXT NOT NULL DEFAULT ''
        )
        """.trimIndent(),
        """
        CREATE TABLE virtual_albums (
          id INTEGER PRIMARY KEY AUTOINCREMENT,
          name TEXT NOT NULL UNIQUE
        )
        """.trimIndent(),
        """
        CREATE TABLE virtual_album_items (
          album_id INTEGER NOT NULL,
          path TEXT NOT NULL,
          PRIMARY KEY (album_id, path)
        )
        """.trimIndent(),
        """
        CREATE TABLE photo_cache (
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
        CREATE TABLE date_overrides (
          path TEXT PRIMARY KEY,
          date_taken INTEGER NOT NULL
        )
        """.trimIndent(),
        """
        CREATE TABLE trash (
          trashed_path TEXT PRIMARY KEY,
          original_path TEXT NOT NULL,
          deleted_at INTEGER NOT NULL
        )
        """.trimIndent(),
        """
        CREATE TABLE rotation_overrides (
          path TEXT PRIMARY KEY,
          quarter_turns INTEGER NOT NULL
        )
        """.trimIndent(),
    )

    fun create(db: SQLiteDatabase) {
        for (sql in CREATE_STATEMENTS) db.execSQL(sql)
    }

    /** Same steps as the Flutter onUpgrade from [oldVersion] to 9. */
    fun migrate(db: SQLiteDatabase, oldVersion: Int) {
        if (oldVersion < 2) {
            db.execSQL(
                """
                CREATE TABLE IF NOT EXISTS notes (
                  path TEXT PRIMARY KEY,
                  tags TEXT NOT NULL DEFAULT '',
                  comment TEXT NOT NULL DEFAULT ''
                )
                """.trimIndent(),
            )
        }
        if (oldVersion < 3) {
            db.execSQL(
                """
                CREATE TABLE IF NOT EXISTS virtual_albums (
                  id INTEGER PRIMARY KEY AUTOINCREMENT,
                  name TEXT NOT NULL UNIQUE
                )
                """.trimIndent(),
            )
            db.execSQL(
                """
                CREATE TABLE IF NOT EXISTS virtual_album_items (
                  album_id INTEGER NOT NULL,
                  path TEXT NOT NULL,
                  PRIMARY KEY (album_id, path)
                )
                """.trimIndent(),
            )
        }
        if (oldVersion < 4) {
            db.execSQL(
                """
                CREATE TABLE IF NOT EXISTS photo_cache (
                  path TEXT PRIMARY KEY,
                  name TEXT NOT NULL,
                  album TEXT NOT NULL,
                  size_bytes INTEGER NOT NULL,
                  modified_at INTEGER NOT NULL,
                  is_video INTEGER NOT NULL
                )
                """.trimIndent(),
            )
        }
        if (oldVersion < 5) {
            db.execSQL(
                """
                CREATE TABLE IF NOT EXISTS date_overrides (
                  path TEXT PRIMARY KEY,
                  date_taken INTEGER NOT NULL
                )
                """.trimIndent(),
            )
            db.execSQL(
                """
                CREATE TABLE IF NOT EXISTS trash (
                  trashed_path TEXT PRIMARY KEY,
                  original_path TEXT NOT NULL,
                  deleted_at INTEGER NOT NULL
                )
                """.trimIndent(),
            )
        }
        if (oldVersion < 6) {
            db.execSQL("ALTER TABLE photo_cache ADD COLUMN aspect_ratio REAL NOT NULL DEFAULT 1.0")
            db.execSQL("ALTER TABLE photo_cache ADD COLUMN date_taken INTEGER")
        }
        if (oldVersion < 7) {
            db.execSQL(
                """
                CREATE TABLE IF NOT EXISTS rotation_overrides (
                  path TEXT PRIMARY KEY,
                  quarter_turns INTEGER NOT NULL
                )
                """.trimIndent(),
            )
        }
        if (oldVersion < 8) {
            db.execSQL("ALTER TABLE photo_cache ADD COLUMN ratio_version INTEGER NOT NULL DEFAULT 0")
        }
        if (oldVersion < 9) {
            db.execSQL("ALTER TABLE photo_cache ADD COLUMN date_version INTEGER NOT NULL DEFAULT 0")
        }
    }
}
