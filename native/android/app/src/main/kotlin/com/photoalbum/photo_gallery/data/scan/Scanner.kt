package com.photoalbum.photo_gallery.data.scan

import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File
import java.nio.file.Files

/**
 * Walks a library folder and returns supported files. Rules: spec section 4.
 * Does not follow symlinks. Skips hidden names unless [showHidden].
 * Skips folders with .nomedia unless [showHidden]. Always skips [TRASH_DIR]
 * at the library root.
 */
class Scanner(private val showHidden: Boolean = false) {

    fun scan(rootPath: String): List<PhotoItem> = scan(File(rootPath))

    fun scan(root: File): List<PhotoItem> {
        val rootAbs = root.absoluteFile
        val out = mutableListOf<PhotoItem>()
        val stack = ArrayDeque<File>()
        if (rootAbs.isDirectory) stack.add(rootAbs)

        while (stack.isNotEmpty()) {
            val dir = stack.removeLast()
            scanDir(dir, rootAbs, out, stack)
        }
        return out.sortedWith(
            compareByDescending<PhotoItem> { it.modifiedAtMs }.thenBy { it.path },
        )
    }

    private fun scanDir(
        dir: File,
        rootAbs: File,
        out: MutableList<PhotoItem>,
        stack: ArrayDeque<File>,
    ) {
        val entries = try {
            dir.listFiles()
        } catch (_: Exception) {
            null
        } ?: return

        if (!showHidden) {
            val hasNoMedia = entries.any { entry ->
                entry.isFile && entry.name.equals(".nomedia", ignoreCase = true)
            }
            if (hasNoMedia) return
        }

        val isRoot = dir.absoluteFile == rootAbs
        for (entry in entries) {
            try {
                val name = entry.name
                if (isRoot && name == TRASH_DIR) continue
                if (!showHidden && name.startsWith(".")) continue
                if (Files.isSymbolicLink(entry.toPath())) continue

                if (entry.isDirectory) {
                    stack.add(entry)
                    continue
                }
                if (!entry.isFile) continue
                if (!MediaTypes.isSupported(name)) continue

                val parent = entry.parentFile ?: continue
                val album = if (parent.absoluteFile == rootAbs) {
                    ""
                } else {
                    parent.relativeTo(rootAbs).invariantSeparatorsPath
                }
                out.add(
                    PhotoItem(
                        path = entry.path,
                        name = name,
                        album = album,
                        sizeBytes = entry.length(),
                        modifiedAtMs = entry.lastModified(),
                        isVideo = MediaTypes.isVideoPath(name),
                    ),
                )
            } catch (_: Exception) {
                // Skip entries that cannot be read and keep scanning.
            }
        }
    }

    companion object {
        const val TRASH_DIR = ".trash"
    }
}
