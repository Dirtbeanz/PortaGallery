package com.photoalbum.photo_gallery.data.thumb

import java.io.File

/**
 * Thumbnail cache key. FNV-1a 32-bit over UTF-16 code units of
 * "<path>|<sizeBytes>|<modifiedAtMs>", lowercase hex, no padding.
 * Must match the Flutter ThumbnailService.key.
 */
object ThumbnailKey {
    fun key(path: String, sizeBytes: Long, modifiedAtMs: Long): String {
        val raw = "$path|$sizeBytes|$modifiedAtMs"
        var hash = -0x7ee3623b // 0x811c9dc5 as a signed Int
        for (c in raw) {
            hash = hash xor c.code
            hash *= 0x01000193
        }
        return Integer.toUnsignedString(hash, 16)
    }

    fun target(dir: File, path: String, sizeBytes: Long, modifiedAtMs: Long): File =
        File(dir, "${key(path, sizeBytes, modifiedAtMs)}.jpg")
}
