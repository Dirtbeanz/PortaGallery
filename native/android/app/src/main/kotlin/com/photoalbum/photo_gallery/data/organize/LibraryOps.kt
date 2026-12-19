package com.photoalbum.photo_gallery.data.organize

import com.photoalbum.photo_gallery.data.db.TrashEntry
import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File

/**
 * File operations for album actions, bulk moves and trash restore.
 * Mirrors the Flutter provider and PhotoService helpers.
 */
class LibraryOps(private val libraryRoot: File) {
    /** Same rule as Flutter PhotoService.uniqueTargetPath. */
    fun uniqueTargetPath(dir: File, fileName: String, excludePath: String? = null): File {
        var target = File(dir, fileName)
        if (target.path == excludePath || !target.exists()) return target
        val dot = fileName.lastIndexOf('.')
        val base = if (dot > 0) fileName.substring(0, dot) else fileName
        val ext = if (dot > 0) fileName.substring(dot) else ""
        var counter = 1
        while (true) {
            target = File(dir, "${base}_$counter$ext")
            if (target.path == excludePath || !target.exists()) return target
            counter++
        }
    }

    /** Rename a folder under the library root. Returns false for bad names or missing/existing targets. */
    fun renameAlbum(albumPath: String, newName: String): Boolean {
        val name = newName.trim()
        if (albumPath.isEmpty() || name.isEmpty() || name.contains('/') || name.contains('\\')) return false
        if (name == "." || name == "..") return false
        val source = File(libraryRoot, albumPath)
        if (!source.isDirectory) return false
        val parent = source.parentFile ?: return false
        val target = File(parent, name)
        if (target.exists()) return false
        return source.renameTo(target)
    }

    /** Move files in an album folder to the library root and delete the folder. Returns moved count. */
    fun dissolveAlbum(albumPath: String): Int {
        if (albumPath.isEmpty()) return 0
        val dir = File(libraryRoot, albumPath)
        if (!dir.isDirectory) return 0
        var moved = 0
        for (entry in dir.listFiles().orEmpty()) {
            if (!entry.isFile) continue
            try {
                val target = uniqueTargetPath(libraryRoot, entry.name)
                if (entry.renameTo(target)) moved++
            } catch (_: Exception) {
            }
        }
        // Delete the folder only when it is empty so nested albums keep their files.
        try {
            dir.delete()
        } catch (_: Exception) {
        }
        return moved
    }

    /** Move photos into an album folder ("" for the library root). Returns moved count. */
    fun movePhotosToAlbum(photos: List<PhotoItem>, albumPath: String): Int {
        val targetDir = if (albumPath.isEmpty()) libraryRoot else File(libraryRoot, albumPath)
        if (!targetDir.isDirectory && !targetDir.mkdirs() && !targetDir.isDirectory) return 0
        var moved = 0
        for (photo in photos) {
            try {
                val source = File(photo.path)
                if (!source.isFile) continue
                val target = uniqueTargetPath(targetDir, photo.name, excludePath = photo.path)
                if (source.renameTo(target)) moved++
            } catch (_: Exception) {
            }
        }
        return moved
    }

    /** Move a trashed file back to its original folder. Returns true when the file was moved. */
    fun restoreTrashItem(item: TrashEntry): Boolean {
        val source = File(item.trashedPath)
        if (!source.isFile) return false
        val original = File(item.originalPath)
        val dir = original.parentFile ?: return false
        if (!dir.isDirectory && !dir.mkdirs() && !dir.isDirectory) return false
        val target = uniqueTargetPath(dir, original.name)
        return try {
            source.renameTo(target)
        } catch (_: Exception) {
            false
        }
    }
}
