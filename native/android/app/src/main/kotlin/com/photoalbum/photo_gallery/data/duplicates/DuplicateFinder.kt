package com.photoalbum.photo_gallery.data.duplicates

import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File
import java.io.RandomAccessFile

/**
 * Duplicate rules from the spec: group by exact file size, then compare
 * FNV-1a 64-bit hashes of the first 64 KB and last 64 KB.
 * Same signature format as the Flutter DuplicateService.
 */
object DuplicateFinder {
    const val CHUNK = 65536
    private val FNV_OFFSET = java.lang.Long.parseUnsignedLong("cbf29ce484222325", 16)
    private const val FNV_PRIME = 0x100000001b3L

    fun fnv1a64(bytes: ByteArray, length: Int = bytes.size): String {
        var hash = FNV_OFFSET
        for (i in 0 until length) {
            hash = hash xor (bytes[i].toLong() and 0xFF)
            hash *= FNV_PRIME
        }
        return java.lang.Long.toHexString(hash)
    }

    /** Returns "length_headhash_tailhash" or null when the file cannot be read. */
    fun signature(path: String): String? {
        return try {
            val file = File(path)
            if (!file.isFile) return null
            RandomAccessFile(file, "r").use { raf ->
                val length = raf.length()
                val head = ByteArray(minOf(CHUNK.toLong(), length).toInt())
                raf.readFully(head)
                val tailHash = if (length > CHUNK) {
                    raf.seek(length - CHUNK)
                    val tail = ByteArray(CHUNK)
                    raf.readFully(tail)
                    fnv1a64(tail)
                } else {
                    ""
                }
                "${length}_${fnv1a64(head)}_$tailHash"
            }
        } catch (_: Exception) {
            null
        }
    }

    fun findDuplicates(
        photos: List<PhotoItem>,
        onProgress: (scanned: Int, total: Int) -> Unit = { _, _ -> },
    ): List<List<PhotoItem>> = findDuplicates(photos, onProgress, null, null)

    /**
     * [lookup] may return a cached signature for an unchanged file; [store]
     * receives each newly read signature so callers can cache it.
     */
    fun findDuplicates(
        photos: List<PhotoItem>,
        onProgress: (scanned: Int, total: Int) -> Unit,
        lookup: ((PhotoItem) -> String?)?,
        store: ((PhotoItem, String) -> Unit)?,
    ): List<List<PhotoItem>> {
        val bySize = LinkedHashMap<Long, MutableList<PhotoItem>>()
        for (photo in photos) {
            bySize.getOrPut(photo.sizeBytes) { mutableListOf() }.add(photo)
        }
        val candidates = bySize.values.filter { it.size > 1 }.flatten()
        if (candidates.isEmpty()) {
            onProgress(0, 0)
            return emptyList()
        }
        val byHash = LinkedHashMap<String, MutableList<PhotoItem>>()
        var scanned = 0
        for (photo in candidates) {
            val cached = lookup?.invoke(photo)
            val sig = if (cached != null) {
                cached
            } else {
                signature(photo.path)?.also { store?.invoke(photo, it) }
            }
            if (sig != null) byHash.getOrPut(sig) { mutableListOf() }.add(photo)
            scanned++
            onProgress(scanned, candidates.size)
        }
        return byHash.values.filter { it.size > 1 }.sortedByDescending { it.size }
    }
}
