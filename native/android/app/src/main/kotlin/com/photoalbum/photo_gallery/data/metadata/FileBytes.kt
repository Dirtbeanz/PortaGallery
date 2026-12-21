package com.photoalbum.photo_gallery.data.metadata

import java.io.File
import java.io.RandomAccessFile

internal object FileBytes {
    fun readPrefix(file: File, size: Int): ByteArray? {
        var raf: RandomAccessFile? = null
        return try {
            if (!file.isFile) return null
            raf = RandomAccessFile(file, "r")
            val length = minOf(file.length(), size.toLong()).toInt()
            val buffer = ByteArray(length)
            var read = 0
            while (read < length) {
                val n = raf.read(buffer, read, length - read)
                if (n <= 0) break
                read += n
            }
            if (read == length) buffer else buffer.copyOf(read)
        } catch (_: Exception) {
            null
        } finally {
            try {
                raf?.close()
            } catch (_: Exception) {
            }
        }
    }
}

// Shared byte readers for EXIF, JPEG, HEIC and MP4 headers.

internal fun u16(b: ByteArray, p: Int, little: Boolean): Int =
    if (little) {
        (b[p].toInt() and 0xFF) or ((b[p + 1].toInt() and 0xFF) shl 8)
    } else {
        ((b[p].toInt() and 0xFF) shl 8) or (b[p + 1].toInt() and 0xFF)
    }

internal fun u32(b: ByteArray, p: Int, little: Boolean): Long =
    if (little) {
        (b[p].toLong() and 0xFF) or
            ((b[p + 1].toLong() and 0xFF) shl 8) or
            ((b[p + 2].toLong() and 0xFF) shl 16) or
            ((b[p + 3].toLong() and 0xFF) shl 24)
    } else {
        ((b[p].toLong() and 0xFF) shl 24) or
            ((b[p + 1].toLong() and 0xFF) shl 16) or
            ((b[p + 2].toLong() and 0xFF) shl 8) or
            (b[p + 3].toLong() and 0xFF)
    }

internal fun u32be(b: ByteArray, p: Int): Long = u32(b, p, little = false)

internal fun hasExifHeader(b: ByteArray, start: Int): Boolean =
    start >= 0 && start + 4 <= b.size &&
        b[start] == 'E'.code.toByte() && b[start + 1] == 'x'.code.toByte() &&
        b[start + 2] == 'i'.code.toByte() && b[start + 3] == 'f'.code.toByte()

/** Index of a TIFF header (II*\0 or MM\0*) in the first 64 bytes, or -1. */
internal fun findTiffHeader(b: ByteArray): Int {
    val end = minOf(b.size - 3, 64)
    var i = 0
    while (i < end) {
        val ii = b[i] == 0x49.toByte() && b[i + 1] == 0x49.toByte() &&
            b[i + 2] == 0x2A.toByte() && b[i + 3] == 0x00.toByte()
        val mm = b[i] == 0x4D.toByte() && b[i + 1] == 0x4D.toByte() &&
            b[i + 2] == 0x00.toByte() && b[i + 3] == 0x2A.toByte()
        if (ii || mm) return i
        i++
    }
    return -1
}
