package com.photoalbum.photo_gallery.data.transfer

import com.photoalbum.photo_gallery.data.metadata.DateResolver
import com.photoalbum.photo_gallery.data.organize.LibraryOps
import com.photoalbum.photo_gallery.data.scan.MediaTypes
import java.io.File
import java.time.ZoneId

/**
 * Import and export rules from the spec:
 * import copies files and stamps the copy with the capture date;
 * export never overwrites an existing file.
 */
class PhotoTransfer(private val libraryRoot: File) {
    private val ops = LibraryOps(libraryRoot)

    /** Copies [source] into the library (optionally a subfolder). Null on failure. */
    fun importFile(source: File, subFolder: String? = null): File? {
        if (!source.isFile) return null
        val dir = targetDir(subFolder) ?: return null
        if (!dir.isDirectory && !dir.mkdirs() && !dir.isDirectory) return null
        val target = ops.uniqueTargetPath(dir, source.name)
        return try {
            source.copyTo(target, overwrite = false)
            val stamp = captureStampMs(source)
            if (stamp != null) {
                try {
                    target.setLastModified(stamp)
                } catch (_: Exception) {
                }
            }
            target
        } catch (_: Exception) {
            target.delete()
            null
        }
    }

    /** Copies [source] into [downloadDir] with a unique name. Null on failure. */
    fun exportFile(source: File, downloadDir: File): File? {
        if (!source.isFile) return null
        if (!downloadDir.isDirectory && !downloadDir.mkdirs() && !downloadDir.isDirectory) return null
        val target = ops.uniqueTargetPath(downloadDir, source.name)
        return try {
            source.copyTo(target, overwrite = false)
            target
        } catch (_: Exception) {
            target.delete()
            null
        }
    }

    private fun targetDir(subFolder: String?): File? {
        val name = subFolder?.trim().orEmpty()
        if (name.isEmpty()) return libraryRoot
        if (name.startsWith("/") || name.contains('\\')) return null
        if (name.split('/').any { it.isEmpty() || it == "." || it == ".." }) return null
        return File(libraryRoot, name)
    }

    private fun captureStampMs(source: File): Long? {
        val date = try {
            DateResolver.resolveDateTaken(source, MediaTypes.isVideoPath(source.name))
        } catch (_: Exception) {
            null
        }
        return date?.atZone(ZoneId.systemDefault())?.toInstant()?.toEpochMilli()
            ?: source.lastModified().takeIf { it > 0 }
    }
}
