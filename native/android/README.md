# PortaGallery Android (native)

Kotlin + Jetpack Compose rewrite for Android. Current milestone: pick a library
folder, scan it in the background, cache the list in SQLite, show a justified
thumbnail grid backed by an on-disk thumbnail cache, open a full-screen
photo/video viewer from any tile, and keep favorites, tags, comments, date
overrides, and rotation in the shared SQLite database.

## Requirements

- Android Studio with Android SDK Platform 36 and build-tools 36
- JDK 17
- Gradle 8.11.1 (the Gradle wrapper jar/scripts are not committed yet; open the
  project in Android Studio, or run an installed `gradle`)

## Build and run

Open `native/android` in Android Studio and run the `app` configuration, or:

```sh
cd native/android
gradle :app:assembleDebug
```

The APK is written to `app/build/outputs/apk/debug/app-debug.apk`.

GitHub Actions also builds a debug APK for each release and attaches it to the
release. Pushes to `main`, `native-rewrite`, and `native-viewer` build the APK
as a workflow artifact. You can start a build by hand from the Actions tab with
**Native builds**.

## First run

1. Tap **Choose folder**.
2. On Android 11+, grant **All files access** if the drive or folder does not
   appear. Return to the dialog and tap **Refresh**.
3. Pick a volume, browse to the photo folder, and tap **Use this folder**.
   You can also type an absolute path.

The selected folder is saved in `config.json`. The app's private files directory
holds `config.json`, `photo_gallery.db`, and `thumbnails/`, matching the names
and layout used by the Flutter app.

## Code map

- `data/Photo.kt` — photo/cache model.
- `data/ConfigStore.kt` — compatible `config.json` read/write with atomic move.
- `data/GalleryDatabase.kt` — opens `photo_gallery.db` directly with
  `user_version` 9 and the shared schema; loads cache scoped to the library
  root, replaces `photo_cache` in one transaction, and reads/writes favorites,
  notes, date overrides, and rotation overrides.
- `data/PhotoScanner.kt` — background folder scan, extension rules, hidden and
  `.nomedia` handling, EXIF dates and aspect ratios.
- `data/ThumbnailStore.kt` — Flutter-compatible FNV-1a cache key, at most 3
  concurrent jobs, 384px longest side, JPEG quality 78, temp-file + rename.
- `ui/GalleryViewModel.kt` — app state, cached startup, background rescan,
  metadata maps, and favorite/rotation/notes/date updates.
- `ui/PhotoGrid.kt` — justified rows at 120dp target height, visible rows only.
- `ui/FolderPickerDialog.kt` — volume/folder browser, all-files access prompt,
  manual path entry.
- `ui/GalleryScreen.kt` — setup and library screens, favorites filter toggle,
  opens the viewer from a tile tap.
- `ui/PhotoViewerScreen.kt` — full-screen pager, image pinch/double-tap zoom,
  overlay bar, and Media3 video playback.
- `MainActivity.kt` — entry point and Material 3 theme.

## Viewer behavior

- Swipe left/right between photos. The top bar shows `position / total` and the
  file name. Tap an image to hide or show the bar. Back closes the viewer.
- Images load through Coil with the disk cache disabled for originals, so large
  files are not copied into cache. Pinch zooms from 1x to 5x and pan stays
  clamped to the image bounds. Double-tap toggles between 1x and 2.5x. Pager
  swiping pauses while the current image is zoomed.
- Videos use AndroidX Media3 ExoPlayer with the default player controls. Only
  the settled current page plays; leaving the page or closing the viewer
  releases the player.
- Top bar heart toggles the favorite for the current photo. The overflow menu
  has Rotate left, Rotate right, Tags & comment, Change date, and Clear date
  override. Tags are comma-separated in the editor and saved as a comma-joined
  list in the shared `notes` table. Date overrides store local midnight in
  `date_overrides`; clearing an override restores the EXIF or cached date.
- Rotation is saved in `rotation_overrides` as 0..3 quarter turns and applies to
  grid tiles, row aspect ratios, and viewer images.
- The library top bar has a favorites-only filter. Favorite tiles show a small
  heart marker.

## Known limits in this milestone

- RAW formats and HEIC on Android 8/9 show placeholders until the thumbnail
  and viewer loaders are extended.
- Video pages do not support pinch zoom; use the Media3 controls.
- No metadata details sheet, share, or delete actions in the viewer yet.
- Date overrides are not applied to the scan cache's `date_taken`; they live in
  `date_overrides` and are merged at read time.
- No map, tags, albums, collections, trash, duplicates, import/export, or
  hidden-folder toggle yet. The database tables for those features already
  exist so later milestones do not need a migration.
- No automated tests in this folder yet. They need an Android SDK/emulator.

## Verification note

The Native builds workflow compiles the debug APK with Gradle 8.11.1 and
Android SDK 36. Local runs still need Android Studio or the same tools.
