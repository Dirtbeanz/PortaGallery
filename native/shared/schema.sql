-- PortaGallery shared SQLite schema (version 9).
-- Keep this compatible with the existing Flutter database so metadata can move
-- between the old app and the native apps.

PRAGMA user_version = 9;

CREATE TABLE IF NOT EXISTS favorites (
  path TEXT PRIMARY KEY,
  added_at INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS notes (
  path TEXT PRIMARY KEY,
  tags TEXT NOT NULL DEFAULT '',
  comment TEXT NOT NULL DEFAULT ''
);

CREATE TABLE IF NOT EXISTS virtual_albums (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  name TEXT NOT NULL UNIQUE
);

CREATE TABLE IF NOT EXISTS virtual_album_items (
  album_id INTEGER NOT NULL,
  path TEXT NOT NULL,
  PRIMARY KEY (album_id, path)
);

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
);

CREATE TABLE IF NOT EXISTS date_overrides (
  path TEXT PRIMARY KEY,
  date_taken INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS trash (
  trashed_path TEXT PRIMARY KEY,
  original_path TEXT NOT NULL,
  deleted_at INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS rotation_overrides (
  path TEXT PRIMARY KEY,
  quarter_turns INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_photo_cache_modified_at
  ON photo_cache(modified_at DESC);
CREATE INDEX IF NOT EXISTS idx_photo_cache_album
  ON photo_cache(album);
CREATE INDEX IF NOT EXISTS idx_virtual_album_items_path
  ON virtual_album_items(path);
CREATE INDEX IF NOT EXISTS idx_trash_original_path
  ON trash(original_path);
