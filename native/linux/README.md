# PortaGallery Linux (Qt 6)

Native Linux app, C++20 + Qt 6 Widgets. See `native/docs/native-spec.md` for
the shared rules. The code has no X11 calls: Qt uses native Wayland in a
Wayland session, and X11 otherwise.

Current state: Linux milestone in progress. The engine is in place with Qt tests:
app data paths, `config.json`, SQLite v9 database (same schema as Flutter and
Android), folder scanner, JPEG EXIF date/orientation/dimensions/embedded
thumbnail readers, HEIC and TIFF-based RAW dimension readers, HEIC and MP4/MOV
video date readers, and thumbnail cache.
At startup the window loads the saved photo list from SQLite and shows it in
the grid, then rescans in the background
and updates the grid. The window picks a library folder, shows a justified
photo grid with true aspect ratios, zoom-aware date groups, sort modes,
hidden-folder toggle, and rescan. Tabs add folder albums, virtual collections
(create, rename, delete, add/remove photos), favorites, and a trash screen
(restore and empty). Album and collection views have List and Grid layouts,
chosen from the Albums menu or the Layout button on each page and saved in
`config.json`. Photos can be searched by name, tags, and comments. Selection
shows a count and buttons for Select All, Clear Selection, Favorite, Move to
Album, Add to Collection, Export, and Delete to Trash. Albums can be renamed,
dissolved into the root, or deleted to the trash.
The grid has five zoom levels, a top-center date indicator while scrolling,
and a visible-only thumbnail queue. Thumbnails stay loaded at the widest
zoom level: memory pixmaps scale with the tile height so the 128 MB cache
holds every visible tile. Video thumbnails use system `ffmpeg`
(fallback `mpv --vo=image`); unsupported images fall back to ImageMagick
(`magick`/`convert`) and `heif-thumbnailer`. The AppImage does not bundle
these command-line tools. A sidecar `native_cache.db` stores GPS data and
duplicate signatures, so repeated Map and Duplicates scans skip file reads.
A Duplicates tab finds files with the same size and the same first and last
64 KB, and moves selected copies to the trash. The Photos menu imports files
to the root or an album (stamping the capture date), exports selected photos
with unique names, and writes a CSV backup report to Downloads. A Settings
tab shows the library path, counts, hidden-folder toggle, rescan, thumbnail
rebuild, duplicate shortcut, config and diagnostic log paths, and version.
A bounded diagnostic log records app and scan events. A banner warns when the
library folder is missing and retries when it returns. A Map tab places photos
with JPEG GPS tags on an online OpenStreetMap tile map. Nearby photos group
into one thumbnail marker with a count badge; zooming in spreads the group
into single thumbnails, and clicking a group zooms in. Double-click
opens the viewer: previous/next, zoom and pan, keyboard
shortcuts, JPEG EXIF info panel, rotation, favorite, date edit with clear, tags
and comment editor, and trash. Videos play in the viewer with libmpv
(software decoding), with play/pause, seek, and mute controls. The "Open with
system player" button opens the video in mpv, haruna, vlc, celluloid, smplayer,
or totem, whichever is installed first.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl` + `F` | Focus search |
| `Esc` | Clear search and return to the grid |
| `Ctrl` + `I` | Import photos |
| `F5` | Rescan library |
| `Ctrl` + `+` / `Ctrl` + `-` | Zoom grid in / out |
| `1` – `5` | Jump to zoom level |
| `Ctrl` + `A` | Select all photos in the grid |
| `Esc` | Clear selection (or close search first) |
| `Delete` | Move selected photos to the trash |
| `←` / `→` | Previous / next photo (viewer) |
| `Ctrl` + `O` | Choose library folder |
| `Ctrl` + `E` | Export selected photos |
| `Ctrl` + `B` | Backup report (CSV) |
| `Ctrl` + `Q` | Quit |

## AppImage

```sh
./native/linux/packaging/build_appimage.sh
```

The script builds a Release binary in `build/native-linux-appimage`, installs it
into an AppDir with Qt 6, the Qt plugins, libmpv, and the needed shared
libraries (glibc and graphics drivers come from the system), then writes
`dist/PortaGallery-x86_64.AppImage`.

Packaging needs `appimagetool` in `PATH` or `~/.local/bin`. Set `QT_PLUGIN_DIR`
if the Qt plugin folder is not found through `qmake6`. Set `OUTPUT` to change
the AppImage path, and `BUILD_DIR` or `APP_DIR` to change the build folders.

## Build and test

Requires Qt 6.4 or newer (Widgets, OpenGLWidgets, Concurrent, Test), SQLite 3
headers, libmpv headers, pkg-config, CMake 3.21+, and a C++20 compiler.

Debian/Ubuntu packages (ffmpeg and imagemagick are recommended for video and
fallback image thumbnails):

```sh
sudo apt install build-essential cmake qt6-base-dev qt6-base-dev-tools libgl1-mesa-dev libsqlite3-dev libmpv-dev mpv ffmpeg imagemagick
```

Arch Linux:

```sh
sudo pacman -S --needed base-devel cmake qt6-base sqlite mpv ffmpeg imagemagick
```

```sh
cmake -S native/linux -B build/native-linux -DCMAKE_BUILD_TYPE=Debug
cmake --build build/native-linux -j"$(nproc)"
ctest --test-dir build/native-linux --output-on-failure
./build/native-linux/portagallery
```
