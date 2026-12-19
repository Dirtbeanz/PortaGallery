package com.photoalbum.photo_gallery.data.trash

import com.photoalbum.photo_gallery.data.db.TrashEntry
import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File

/** Trash file naming, matching the Flutter _uniqueTrashPath. */
object TrashPlanner {
    fun uniqueTrashName(name: String, stampMs: Long, exists: (String) -> Boolean): String {
        var candidate = "${stampMs}_$name"
        var counter = 1
        while (exists(candidate)) {
            candidate = "${stampMs}_${counter}_$name"
            counter++
        }
        return candidate
    }
}

/**
 * Moves files to `<library>/.trash/`. Same rules as the Flutter
 * GalleryProvider.moveToTrash. Trash rows are stored in the database through
 * [onTrashed].
 */
class TrashManager(
    private val libraryRoot: File,
    private val onTrashed: (List<TrashEntry>) -> Unit = {},
) {
    fun moveToTrash(photos: List<PhotoItem>, nowMs: Long = System.currentTimeMillis()): List<TrashEntry> {
        if (photos.isEmpty()) return emptyList()
        val dir = File(libraryRoot, ".trash")
        if (!dir.isDirectory && !dir.mkdirs() && !dir.isDirectory) return emptyList()

        val items = mutableListOf<TrashEntry>()
        for (photo in photos) {
            try {
                val name = TrashPlanner.uniqueTrashName(photo.name, nowMs) { File(dir, it).exists() }
                val target = File(dir, name)
                val source = File(photo.path)
                if (source.isFile) {
                    if (!source.renameTo(target)) {
                        source.copyTo(target, overwrite = false)
                        source.delete()
                    }
                }
                items.add(TrashEntry(trashedPath = target.path, originalPath = photo.path, deletedAtMs = nowMs))
            } catch (_: Exception) {
            }
        }
        if (items.isEmpty()) return emptyList()
        onTrashed(items)
        return items
    }
}
