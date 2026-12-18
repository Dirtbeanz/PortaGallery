# PortaGallery native apps

This folder holds the native rewrite:

- `android/` — Kotlin + Jetpack Compose app for Android.
- `linux/` — Qt 6 + C++ app for Linux desktop.
- `shared/` — Rules both apps must follow, including the SQLite schema.

The Flutter app stays in the repository root until the native apps replace it.

## Goal

Good performance and good platform fit on Android and Linux. The two apps have
separate codebases and share data rules, not UI code.

## First milestone

The first milestone is a usable library browser:

1. Pick a photo library folder.
2. Scan it and save the photo list in SQLite.
3. Show cached photos immediately on the next launch.
4. Show a fast justified thumbnail grid.
5. Cache thumbnails on disk and limit parallel thumbnail work.

Viewer, video playback, tags, albums, collections, trash, duplicates, and maps
come in later milestones.

## Shared rules

- Use the SQLite schema in `shared/schema.sql`. Keep table and column names
  unchanged so the existing Flutter database can be opened by the native apps.
- Keep `config.json` compatible with the Flutter app:
  `{"libraryPath": "...", "showHiddenFolders": false}`.
- Supported image extensions: JPG/JPEG/JPE/JFIF, PNG, GIF, BMP, WEBP,
  HEIC/HEIF, AVIF, TIFF, and the camera RAW extensions listed in
  `lib/services/photo_service.dart`.
- Supported video extensions: MP4, MOV, AVI, MKV, WEBM, M4V, 3GP/3GPP, WMV,
  FLV/F4V, MPG/MPEG, M2TS/MTS/TS, OGV/OGG, VOB, ASF, RM/RMVB.
- Skip hidden files and folders unless `showHiddenFolders` is true. Skip any
  folder that contains a `.nomedia` file when it is false.
- Always skip `.trash` when scanning, even when `showHiddenFolders` is true.
- Sort the initial photo list by modified date, newest first.
- Use at most 3 thumbnail jobs at once. Write thumbnails to a temp file, then
  rename it into place.

## Data locations

- Linux: `$XDG_DATA_HOME/com.photoalbum.photo_gallery`, or
  `~/.local/share/com.photoalbum.photo_gallery` when `XDG_DATA_HOME` is unset.
  `photo_gallery.db`, `config.json`, and `thumbnails/` live there.
- Android: the app's private files directory. `photo_gallery.db`,
  `config.json`, and `thumbnails/` live there.

## Next milestones

1. First milestone above.
2. Full-screen viewer, zoom, swipe, keyboard navigation on Linux, video
   playback.
3. Favorites, tags, comments, date overrides, rotation.
4. Albums, collections, trash, duplicate finder, backup report.
5. Map, import, export, share, drive-missing handling.

## Build notes

GitHub Actions builds a debug APK and a Linux AppImage for each release and
attaches both files to the release. Pushes to `main`, `native-rewrite`, and
`native-viewer` also build both files as workflow artifacts. See
`android/README.md` and `linux/README.md` for local build steps.
