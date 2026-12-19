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
