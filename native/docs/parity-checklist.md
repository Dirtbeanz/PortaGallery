# Parity checklist

Status: `[ ]` not started, `[~]` in progress, `[x]` done and tested.
Android is built first. Linux follows after Android reaches full parity.

Status note: [x] items are done on Android unless marked otherwise.

## Engine

- [x] Config file read/write (compatible `config.json`)
- [x] SQLite v9 open, migrate, read, write (shared schema)
- [x] Folder scan: extension rules, hidden, `.nomedia`, `.trash`, symlinks
- [x] EXIF date parse (JPEG, HEIC) and video creation date
- [ ] Modified-time fallback for files without a date
- [ ] Date overrides
- [~] EXIF orientation and aspect ratio (JPEG header reader done; HEIC/RAW sizes pending)
- [x] Thumbnail cache (FNV-1a key, 320 px, quality 70, atomic, max 3 jobs)
- [x] Embedded EXIF thumbnail fast path
- [x] Thumbnail ratio check and regeneration
- [ ] Android image decoder generator wired to the app (code added, not tested on a device)
- [ ] Cached startup from SQLite, background rescan
- [ ] Android drive picker and permissions
- [ ] Linux folder picker

## Grid

- [ ] Justified grid with true aspect ratio
- [ ] 4 zoom levels
- [ ] Zoom-aware date groups
- [ ] Top-center date indicator
- [ ] Sort modes (date taken, name, date modified, size; asc/desc)
- [ ] Lazy rows with bounded thumbnail requests (18,000-item test)
- [ ] Video badge on tiles
- [ ] Placeholders for missing thumbnails

## Viewer

- [ ] Full-screen viewer, zoom, swipe
- [ ] Preload previous and next
- [ ] Keyboard navigation (Linux)
- [ ] EXIF metadata panel
- [ ] Rotate left/right, saved
- [ ] Date-taken editing
- [ ] Tags and comments editor
- [ ] Favorite toggle
- [ ] Delete to trash
- [ ] Video playback (media3 / libmpv)
- [ ] Open with system player (Linux)

## Organizing

- [ ] Favorites view
- [ ] Folder albums view
- [ ] Album rename, dissolve, delete to trash
- [ ] Virtual collections (create, add/remove, view)
- [ ] Search (name, tags, comments)
- [ ] Bulk select and bulk actions
- [ ] Trash screen (restore, empty)

## Rest

- [ ] Duplicate finder and cleanup
- [ ] Import to album / root with date stamping
- [ ] Export/download with unique name
- [ ] Share (Android)
- [ ] Backup CSV report
- [ ] Settings screen (library, hidden folders, stats, about, rebuild thumbs)
- [ ] Diagnostic log
- [ ] Drive-missing banner and auto-rescan
- [ ] Map view with GPS markers (online tiles)
- [ ] Dark/light theme
- [ ] Linux keyboard shortcuts

## Packaging

- [ ] Android release build and signing
- [ ] Linux AppImage
- [ ] CI: tests on both platforms, artifacts
- [ ] Migration notes from Flutter
