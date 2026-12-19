package com.photoalbum.photo_gallery.platform

import android.content.ContentResolver
import android.net.Uri
import android.provider.OpenableColumns
import java.io.File

/** Copies content URIs from the Android file picker into a temp folder. */
object AndroidImporter {

    /**
     * Copies [uri] to [tempDir] under its display name. The caller passes the
     * temp file to the import logic and deletes it afterwards.
     */
    fun copyToTemp(resolver: ContentResolver, uri: Uri, tempDir: File): File? {
        return try {
            if (!tempDir.isDirectory && !tempDir.mkdirs() && !tempDir.isDirectory) return null
            val name = displayName(resolver, uri) ?: ("import_${System.nanoTime()}")
            val safe = name.substringAfterLast('/').substringAfterLast('\\').ifEmpty { "import.bin" }
            val target = uniqueFile(tempDir, safe)
            resolver.openInputStream(uri)?.use { input ->
                target.outputStream().use { output -> input.copyTo(output) }
            } ?: return null
            if (target.length() == 0L) {
                target.delete()
                null
            } else {
                target
            }
        } catch (_: Exception) {
            null
        }
    }

    private fun displayName(resolver: ContentResolver, uri: Uri): String? {
        try {
            resolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
                if (c.moveToFirst()) {
                    val index = c.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                    if (index >= 0) return c.getString(index)
                }
            }
        } catch (_: Exception) {
        }
        return uri.lastPathSegment
    }

    private fun uniqueFile(dir: File, name: String): File {
        var target = File(dir, name)
        if (!target.exists()) return target
        val dot = name.lastIndexOf('.')
        val base = if (dot > 0) name.substring(0, dot) else name
        val ext = if (dot > 0) name.substring(dot) else ""
        var counter = 1
        while (target.exists()) {
            target = File(dir, "${base}_$counter$ext")
            counter++
        }
        return target
    }
}
