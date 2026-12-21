# Parity checklist

Status: `[ ]` not started, `[~]` in progress, `[x]` done and tested.
Android is built first. Linux follows after Android reaches full parity.

Status note: [x] items are done on Android unless marked otherwise.

## Engine

- [x] Config file read/write (compatible `config.json`)
- [x] SQLite v9 open, migrate, read, write (shared schema)
- [x] Folder scan: extension rules, hidden, `.nomedia`, `.trash`, symlinks
- [x] EXIF date parse (JPEG, HEIC) and video creation date
- [x] Modified-time fallback for files without a date
- [x] Date overrides
- [~] EXIF orientation and aspect ratio (Linux: JPEG, HEIC and TIFF-based RAW sizes done; Android HEIC/RAW sizes pending)
- [x] Thumbnail cache (FNV-1a key, 320 px, quality 70, atomic, max 3 jobs)
- [x] Embedded EXIF thumbnail fast path
- [x] Thumbnail ratio check and regeneration
- [x] Cached thumbnail check against the original ratio and EXIF orientation
- [ ] Android image decoder generator wired to the app (code added, not tested on a device)
- [x] Cached startup from SQLite with background rescan
- [x] Favorites, notes, date and rotation overrides read at startup and kept in the grid
- [ ] Android drive picker and permissions
- [ ] Linux folder picker

## Grid

- [x] Justified grid with true aspect ratio
- [x] 4 zoom levels
- [x] Zoom-aware date groups
- [x] Top-center date indicator
- [x] Sort modes (date taken, name, date modified, size; asc/desc)
- [x] Lazy rows with bounded thumbnail requests (18,000-item test)
- [x] Video badge on tiles
- [x] Placeholders for missing thumbnails
- [x] Zoom keeps the same timeline region visible
- [x] Cached thumbnail ratio check against the original
- [x] Compose UI tests for the grid screen and ViewModel tests (Robolectric)
- [ ] Grid screen checked on a real device

## Viewer

- [x] Full-screen viewer, zoom, swipe (logic and UI tests, not viewed on a device)
- [x] Preload previous and next
- [x] Keyboard navigation (Linux)
- [x] Info panel with EXIF metadata (dimensions, camera, ISO, aperture, shutter, focal length, location)
- [x] Rotate left and right, saved as quarter turns
- [x] Date-taken editing with clear override
- [x] Tags and comments editor
- [x] Favorite toggle, saved in the database
- [x] Delete to trash with confirm dialog, saved in the database
- [x] Video playback (Android media3; Linux libmpv)
- [x] Open with system player (Linux)

## Organizing

- [x] Favorites view
- [x] Folder albums view (album cards, album detail, empty folders)
- [x] Album rename, dissolve, delete to trash
- [x] Virtual collections (create, add/remove, view)
- [x] Search (name, tags, comments)
- [x] Bulk select and bulk actions
- [x] Trash screen (restore, empty)

## Rest

- [x] Duplicate finder and cleanup
- [x] Import to album / root with date stamping
- [x] Export/download with unique name
- [x] Share (Android)
- [x] Backup CSV report
- [x] Settings screen (library, hidden folders, stats, about, rebuild thumbs)
- [x] Diagnostic log
- [x] Drive-missing banner and auto-rescan
- [x] Map view with GPS markers (online tiles)
- [x] Dark/light theme
- [x] Linux keyboard shortcuts

## Linux (Qt 6)

Started after Android reached parity. Engine is done and tested with CTest.

- [x] App data paths (`$XDG_DATA_HOME/com.photoalbum.photo_gallery`)
- [x] `config.json` read/write, keeps unknown keys, atomic write
- [x] SQLite v9 create, upgrade from older versions, reject newer, full read/write
- [x] Folder scan: extension rules, hidden, `.nomedia`, `.trash`, symlinks
- [x] JPEG EXIF dates (Original, Digitized, DateTime), orientation, dimensions
- [x] HEIC and RAW dimensions with EXIF orientation (Linux)
- [x] Embedded EXIF thumbnail reader (JPEG)
- [x] Thumbnail cache: FNV-1a key, 320 px, quality 70, embedded fast path, ratio check, atomic write
- [x] Folder picker, background scan, thumbnail grid, 4 zoom levels, hidden toggle, rescan in the window
- [x] Cached startup from SQLite with background rescan
- [x] Viewer: previous/next, zoom and pan, keyboard shortcuts, JPEG EXIF info panel, rotation, favorite, trash with confirm
- [x] Trash planner: unique names in `.trash`, move and copy fallback
- [x] HEIC and video dates (Linux)
- [x] Justified grid with true aspect ratio, date groups, sort (Linux)
- [x] Folder albums list and album detail view
- [x] Virtual collections: create, rename, delete, open, add selected photos, remove photos
- [x] Trash screen: list, restore with unique name and metadata move, empty trash
- [x] Viewer date edit and tags/comment editor (Linux)
- [x] Favorites view, search, bulk actions, album rename/dissolve/delete (Linux)
- [x] Duplicates finder and cleanup (Linux)
- [x] Import to album/root, export with unique names, CSV report (Linux)
- [x] Settings screen, diagnostic log, drive-missing banner, map (Linux)
- [x] Video playback (libmpv), open with system player (Linux)
- [x] AppImage packaging (Linux)

## Packaging

- [ ] Android release build and signing
- [x] Linux AppImage
- [ ] CI: tests on both platforms, artifacts
- [ ] Migration notes from Flutter
