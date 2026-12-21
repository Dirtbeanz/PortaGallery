# PortaGallery native spec

This file is the source of truth for both native apps. If code and this spec
disagree, fix the code or change this spec first. Do not let them drift.

The Flutter app is the reference for behavior until a native app replaces it.

## 1. Goal

A gallery for photos and videos stored on an external drive, on Android and on
Linux desktop, with the same data and the same behavior as the Flutter app.
Nothing is uploaded. Local metadata stays on the device.

## 2. Stacks and platforms

- **Android:** Kotlin + Jetpack Compose. `minSdk` 26, `compileSdk`/`targetSdk`
  36, JDK 17. Separate Gradle build in `native/android/`.
- **Linux:** C++20 + Qt 6 Widgets. CMake build in `native/linux/`. Video
  uses libmpv (not Qt Multimedia) with software decoding. HEIC/RAW thumbnails
  will use `libheif` and ImageMagick, as in the Flutter app.
- **Linux AppImage:** `native/linux/packaging/build_appimage.sh` builds a
  self-contained AppDir (Qt 6, Qt plugins, libmpv, and its shared libraries;
  glibc and graphics drivers come from the system) and writes
  `dist/PortaGallery-x86_64.AppImage`.
- The two apps share no source code. Rules live here, not in a shared library.

## 3. Data compatibility

Both apps must work with data already created by the Flutter app. Never
silently change or delete that data.

### 3.1 Data location

All files live in one app data folder:

- **Linux:** `$XDG_DATA_HOME/com.photoalbum.photo_gallery`, or
  `~/.local/share/com.photoalbum.photo_gallery` when `XDG_DATA_HOME` is unset.
- **Android:** the app's private files directory (`context.filesDir`).

Inside that folder:

- `config.json`
- `photo_gallery.db`
- `thumbnails/`

### 3.2 `config.json`

Compatible JSON object. Keep unknown keys when writing.

```json
{
  "libraryPath": "/path/to/photos",
  "showHiddenFolders": false,
  "theme": "system",
  "accentColor": "blue"
}
```

- `libraryPath`: the selected library root. Missing or empty means not set.
- `showHiddenFolders`: default `false`.
- `theme`: `system` (default), `light`, or `dark`.
- `accentColor`: `blue` (default), `violet`, `green`, or `amber`.
- Write atomically: write a temp file in the same folder, then rename it.

### 3.3 SQLite schema

- File: `photo_gallery.db`, SQLite, `user_version` = 9. Frozen copy in
  `docs/schema-v9.sql`.
- Tables: `favorites`, `notes`, `virtual_albums`, `virtual_album_items`,
  `photo_cache`, `date_overrides`, `trash`, `rotation_overrides`.
- Open an existing Flutter database in place. Do not copy or convert it.
- If `user_version` is higher than 9, refuse to write and show a clear error.
- If `user_version` is lower than 9, apply the Flutter migrations up to 9.
- Store paths exactly as the Flutter app does (absolute paths as strings).
- `notes.tags` is a comma-joined string. `notes.comment` is trimmed.
- `favorites.added_at`, `trash.deleted_at`, `photo_cache.modified_at`,
  `photo_cache.date_taken`, and `date_overrides.date_taken` are Unix
  milliseconds.
- `rotation_overrides.quarter_turns` is a signed number of quarter turns.
- `photo_cache.album` is the folder path relative to the library root, or `''`
  at the root.

### 3.4 Thumbnail cache

- Folder: `thumbnails/` in the data folder.
- File name: `<key>.jpg`.
- Key: FNV-1a 32-bit hash over the UTF-16 code units of
  `"<path>|<sizeBytes>|<modifiedAtMs>"`, printed as lowercase hex with no
  padding. Same input as the Flutter app (`thumbnail_service.dart`).
- Longest side: 320 px for decoded images. JPEG quality 70.
- JPEG fast path: if the image has an embedded EXIF thumbnail at least 128 px
  on its longest side and no larger than 2 MB, reuse it after applying EXIF
  orientation 3, 6, or 8. Orientation 1 is used as-is. Other orientations
  fall back to full decode. Re-encoded embedded thumbnails use JPEG quality 80
  with EXIF removed.
- Atomic write: write to a temp file in the same folder, then rename.
- At most 3 thumbnail jobs at once.
- Failed thumbnails are not retried in a loop. Show a placeholder.
- If a thumbnail exists but its aspect ratio differs from the trusted original
  ratio by more than 5%, regenerate it.
- Never decode the full original in a grid cell. Placeholders until ready.

## 4. Scanning rules

- Supported image extensions: `jpg jpeg jpe jfif png gif bmp webp heic heif
  avif tif tiff jp2 j2k jxl svg ico cur psd psb mpo insp raw dng cr2 cr3 crw
  nef nrw arw srf sr2 orf rw2 pef raf 3fr fff mef mos mrw x3f erf rwl kdc dcr
  ari srw iiq r3d ptx cap rwz` (with a dot, lower-case compare).
- Supported video extensions: `mp4 mov avi mkv webm m4v 3gp 3gpp wmv flv f4v
  mpg mpeg m2ts mts ts ogv ogg vob asf rm rmvb`.
- Do not follow symlinks.
- Hidden files and folders (name starts with `.`) are skipped unless
  `showHiddenFolders` is true.
- `.trash` at the library root is always skipped, even with
  `showHiddenFolders` true.
- A folder that contains a `.nomedia` file is skipped, including its
  subfolders, unless `showHiddenFolders` is true.
- `album` = folder path relative to the library root, or `''` at the root.
- Unreadable folders and files are skipped without stopping the scan.
- Default order: date taken, newest first. Photos without a date sort by
  modified time.
- Sort modes: date taken, name, date modified, size. Each can be ascending or
  descending.

## 5. Dates and metadata

- Image date order: EXIF `DateTimeOriginal`, then `DateTimeDigitized`, then
  `DateTime`. Parsed for JPEG and HEIC/HEIF.
- Video date: MP4/MOV creation time.
- If no date is found, use the file's modified time for sorting and grouping.
- Dates are treated as local times (no time zone conversion).
- A `date_overrides` row replaces the date for sorting, grouping, and display.
- GPS is read from JPEG EXIF only.
- EXIF orientation is applied to previews and thumbnails.

## 6. Other behavior rules

- **Duplicates:** group by exact file size, then compare FNV-1a hashes of the
  first 64 KB and the last 64 KB.
- **Trash:** move files to `<library>/.trash/`. Emptying the trash deletes
  files permanently. Restoring puts files back at their original path.
- **Import:** copy files, do not move. Stamp the copy with the source capture
  date when known.
- **Export:** never overwrite an existing file. Use a unique name instead.
- **Delete from album:** move photos to trash, never delete directly.
- **UI:** Material 3 look on Android; a clean desktop layout on Linux. Dark
  and light themes follow the system.

## 7. Architecture rules

- Keep pure rules (scanning filters, date parsing, hashing, sorting,
  duplicate grouping) out of UI code so they can be unit tested.
- Storage code only reads and writes data. It does not touch UI state.
- Android: packages `data/` (config, database, scanner, thumbnails),
  `ui/` (screens, view models), `platform/` (permissions, drives, video).
- Linux: `src/` with small classes per responsibility (`AppPaths`,
  `ConfigStore`, `Database`, `Scanner`, `ThumbnailCache`, `GalleryModel`,
  widgets). QWidget models expose data to views; views do not run I/O.
- Long work (scan, hashing, thumbnail work) runs off the UI thread.
- No placeholder-only features. A feature lands when it works end to end.

## 8. Testing rules

- Android: JUnit tests in `native/android/app/src/test/`. Add Compose UI
  tests when UI logic lands.
- Linux: Qt Test cases in `native/linux/tests/`, run with CTest.
- Test fixtures (sample images with EXIF, HEIC, videos) live in
  `native/testdata/` and are shared by both test suites.
- Every rule in this spec needs a test. Copy the Flutter test cases for EXIF
  dates, orientation, thumbnails, duplicates, and import logic as they are
  ported.
- CI runs all tests and analysis on every push for both platforms. Builds use
  release settings when a release build is added.
- A milestone is done only when its tests pass and the parity checklist is
  updated.

## 9. Milestones

0. **Bootstrap** — branch, folder layout, builds, tests, CI, spec, checklist.
1. **Engine (Android)** — config, SQLite v9 layer, scanner, EXIF dates,
   thumbnail cache, folder picker, cached startup, background rescan.
2. **Grid (Android)** — justified grid, 4 zoom levels, date groups, sort,
   top date indicator, placeholders, lazy rows.
3. **Viewer (Android)** — zoom, swipe, preload, EXIF panel, rotate, trash.
4. **Organize (Android)** — favorites, tags/comments, folder albums, virtual
   collections, search, bulk actions, trash, date override.
5. **Rest (Android)** — duplicates, import/export/share, settings, diagnostic
   log, drive-missing banner, CSV report, video playback and thumbnails, map.
6. **Linux** — same features on Qt, same data, AppImage packaging.
7. **Release** — signed release APK, migration notes, replace Flutter.
