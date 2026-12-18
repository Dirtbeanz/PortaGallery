# PortaGallery Android (native)

Kotlin + Jetpack Compose rewrite for Android. This is the first milestone: pick
a library folder, scan it in the background, cache the list in SQLite, and show
a justified thumbnail grid backed by an on-disk thumbnail cache.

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
  root and replaces `photo_cache` in one transaction.
- `data/PhotoScanner.kt` — background folder scan, extension rules, hidden and
  `.nomedia` handling, EXIF dates and aspect ratios.
- `data/ThumbnailStore.kt` — Flutter-compatible FNV-1a cache key, at most 3
  concurrent jobs, 384px longest side, JPEG quality 78, temp-file + rename.
- `ui/GalleryViewModel.kt` — app state, cached startup, background rescan.
- `ui/PhotoGrid.kt` — justified rows at 120dp target height, visible rows only.
- `ui/FolderPickerDialog.kt` — volume/folder browser, all-files access prompt,
  manual path entry.
- `ui/GalleryScreen.kt` — setup and library screens.
- `MainActivity.kt` — entry point and Material 3 theme.

## Known limits in this milestone

- Tap on a tile does not open a viewer yet.
- No video playback yet; video tiles use a 1-second frame thumbnail.
- RAW formats and HEIC on Android 8/9 show placeholders until the thumbnail
  loaders are extended.
- Draft orientation/date changes are not saved back to the DB after thumbnail
  generation yet; the scan result is the source for those values.
- No map, tags, albums, collections, trash, duplicates, import/export, or
  hidden-folder toggle yet. The database tables for those features already
  exist so later milestones do not need a migration.
- No automated tests in this folder yet. They need an Android SDK/emulator.

## Verification note

The workspace used to create this milestone has no Java, Gradle, or Android
SDK, so it was not compiled or run here. Run `gradle :app:assembleDebug` or
Android Studio before merging.
