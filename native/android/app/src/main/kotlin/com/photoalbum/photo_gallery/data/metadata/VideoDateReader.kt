package com.photoalbum.photo_gallery.data.metadata

import java.io.File
import java.io.RandomAccessFile
import java.time.Instant
import java.time.LocalDateTime
import java.time.ZoneId

/**
 * Reads the creation date from an MP4/MOV `mvhd` box. Port of the Flutter
 * readVideoDateQuick. Scans the first and last 256 KB.
 */
object VideoDateReader {
    private const val WINDOW = 262144
    private const val EPOCH_OFFSET_1904 = 2082844800L

    fun read(file: File): LocalDateTime? {
        if (!file.isFile) return null
        var raf: RandomAccessFile? = null
        try {
            val length = file.length()
            raf = RandomAccessFile(file, "r")
            val head = readWindow(raf, 0, minOf(length, WINDOW.toLong()).toInt())
            parse(head)?.let { return it }
            if (length > WINDOW) {
                val tail = readWindow(raf, length - WINDOW, WINDOW)
                return parse(tail)
            }
            return null
        } catch (_: Exception) {
            return null
        } finally {
            try {
                raf?.close()
            } catch (_: Exception) {
            }
        }
    }

    private fun readWindow(raf: RandomAccessFile, offset: Long, size: Int): ByteArray {
        raf.seek(offset)
        val buf = ByteArray(size)
        var read = 0
        while (read < size) {
            val n = raf.read(buf, read, size - read)
            if (n <= 0) break
            read += n
        }
        return if (read == size) buf else buf.copyOf(read)
    }

    private fun parse(b: ByteArray): LocalDateTime? {
        var i = 0
        while (i + 20 <= b.size) {
            val isMvhd = b[i] == 0x6D.toByte() && b[i + 1] == 0x76.toByte() &&
                b[i + 2] == 0x68.toByte() && b[i + 3] == 0x64.toByte()
            if (isMvhd) {
                val version = b[i + 4].toInt() and 0xFF
                val seconds: Long
                if (version == 1) {
                    if (i + 16 > b.size) {
                        i++
                        continue
                    }
                    val high = u32be(b, i + 8)
                    val low = u32be(b, i + 12)
                    if (high != 0L) {
                        i++
                        continue
                    }
                    seconds = low
                } else {
                    seconds = u32be(b, i + 8)
                }
                val unix = seconds - EPOCH_OFFSET_1904
                if (unix > 0) {
                    val date = LocalDateTime.ofInstant(
                        Instant.ofEpochSecond(unix),
                        ZoneId.systemDefault(),
                    )
                    if (date.year in 1990..2100) return date
                }
            }
            i++
        }
        return null
    }

    private fun u32be(b: ByteArray, p: Int): Long =
        ((b[p].toLong() and 0xFF) shl 24) or
            ((b[p + 1].toLong() and 0xFF) shl 16) or
            ((b[p + 2].toLong() and 0xFF) shl 8) or
            (b[p + 3].toLong() and 0xFF)
}
