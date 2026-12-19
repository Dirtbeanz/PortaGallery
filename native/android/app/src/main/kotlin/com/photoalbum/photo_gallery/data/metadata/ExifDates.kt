package com.photoalbum.photo_gallery.data.metadata

import java.io.File
import java.io.RandomAccessFile
import java.time.LocalDateTime
import java.time.format.DateTimeFormatter
import java.time.format.DateTimeParseException
import java.time.format.ResolverStyle
import java.util.Locale

/**
 * Reads photo capture dates. Port of the Flutter quick readers:
 * JPEG EXIF (first 64 KB) and HEIC Exif item.
 * Order: DateTimeOriginal, DateTimeDigitized, then DateTime.
 */
object ExifDates {
    private val FORMATTER: DateTimeFormatter =
        DateTimeFormatter.ofPattern("uuuu-MM-dd HH:mm:ss", Locale.US)
            .withResolverStyle(ResolverStyle.STRICT)

    /** JPEG or HEIC/HEIF capture date, or null when none is found. */
    fun read(file: File): LocalDateTime? {
        if (!file.isFile) return null
        val jpeg = readJpeg(file, 65536)
        if (jpeg != null) return jpeg
        return readHeic(file)
    }

    fun readJpeg(file: File, prefixBytes: Int = 65536): LocalDateTime? {
        val header = FileBytes.readPrefix(file, prefixBytes) ?: return null
        return parseJpegDate(header)
    }

    fun parseJpegDate(header: ByteArray): LocalDateTime? {
        if (header.size < 12) return null
        if (!JpegInspector.isJpeg(header)) return null
        var off = 2
        while (off + 9 < header.size) {
            if ((header[off].toInt() and 0xFF) != 0xFF) {
                off++
                continue
            }
            val marker = header[off + 1].toInt() and 0xFF
            if (marker == 0xD8 || marker == 0xD9) {
                off += 2
                continue
            }
            if (marker == 0xDA) break
            if (marker in 0xD0..0xD7) {
                off += 2
                continue
            }
            if (off + 3 >= header.size) break
            val len = ((header[off + 2].toInt() and 0xFF) shl 8) or
                (header[off + 3].toInt() and 0xFF)
            if (len < 2) break
            if (marker == 0xE1) {
                val date = parseExifApp1(header, off + 4, len - 2)
                if (date != null) return date
            }
            off += 2 + len
        }
        return null
    }

    private fun parseExifApp1(data: ByteArray, start: Int, length: Int): LocalDateTime? {
        if (length < 14 || start < 0 || start + 14 > data.size) return null
        if (!(data[start] == 'E'.code.toByte() && data[start + 1] == 'x'.code.toByte() &&
                data[start + 2] == 'i'.code.toByte() && data[start + 3] == 'f'.code.toByte())
        ) {
            return null
        }
        return parseTiffDate(data, start + 6)
    }

    /** Parses a TIFF/EXIF block starting at [tiff]. */
    fun parseTiffDate(data: ByteArray, tiff: Int): LocalDateTime? {
        try {
            if (tiff < 0 || tiff + 8 > data.size) return null
            val little = data[tiff] == 0x49.toByte()
            if (u16(data, tiff + 2, little) != 0x002A) return null
            val ifd0Long = tiff + u32(data, tiff + 4, little)
            if (ifd0Long < 0 || ifd0Long + 2 > data.size) return null
            val ifd0 = ifd0Long.toInt()
            val count0 = u16(data, ifd0, little)
            var entry = ifd0 + 2
            var modification: LocalDateTime? = null
            var exifIfdOffset: Long? = null
            var i = 0
            while (i < count0 && entry + 12 <= data.size) {
                val tag = u16(data, entry, little)
                if (tag == 0x0132) {
                    modification = modification ?: exifDateValue(data, tiff, entry, little)
                } else if (tag == 0x8769) {
                    exifIfdOffset = u32(data, entry + 8, little)
                }
                entry += 12
                i++
            }
            val offset = exifIfdOffset
            if (offset != null) {
                val exifIfdLong = tiff + offset
                if (exifIfdLong >= 0 && exifIfdLong + 2 <= data.size) {
                    val exifIfd = exifIfdLong.toInt()
                    val countE = u16(data, exifIfd, little)
                    var e = exifIfd + 2
                    var original: LocalDateTime? = null
                    var digitized: LocalDateTime? = null
                    var j = 0
                    while (j < countE && e + 12 <= data.size) {
                        val tag = u16(data, e, little)
                        if (tag == 0x9003) {
                            original = original ?: exifDateValue(data, tiff, e, little)
                        } else if (tag == 0x9004) {
                            digitized = digitized ?: exifDateValue(data, tiff, e, little)
                        }
                        e += 12
                        j++
                    }
                    if (original != null) return original
                    if (digitized != null) return digitized
                }
            }
            return modification
        } catch (_: Exception) {
            return null
        }
    }

    private fun exifDateValue(
        b: ByteArray,
        tiff: Int,
        entry: Int,
        little: Boolean,
    ): LocalDateTime? {
        try {
            if (entry + 12 > b.size) return null
            val type = u16(b, entry + 2, little)
            val count = u32(b, entry + 4, little)
            if (type != 2 || count < 19 || count > 128) return null
            val offsetLong = if (count > 4) tiff + u32(b, entry + 8, little) else (entry + 8).toLong()
            if (offsetLong < 0 || offsetLong + 19 > b.size) return null
            val text19 = String(b, offsetLong.toInt(), 19, Charsets.US_ASCII)
            val datePart = text19.substring(0, 10).replace(':', '-')
            val result = LocalDateTime.parse(datePart + text19.substring(10), FORMATTER)
            if (result.year in 1901..2099) return result
        } catch (_: DateTimeParseException) {
        } catch (_: Exception) {
        }
        return null
    }

    /** Reads the Exif date from a HEIC/HEIF file via meta/iinf/iloc boxes. */
    fun readHeic(file: File): LocalDateTime? {
        var raf: RandomAccessFile? = null
        try {
            if (!file.isFile) return null
            val fileLength = file.length()
            if (fileLength < 12) return null
            raf = RandomAccessFile(file, "r")
            val prefixLen = minOf(fileLength, 1024L * 1024L).toInt()
            val prefix = ByteArray(prefixLen)
            var read = 0
            while (read < prefixLen) {
                val n = raf.read(prefix, read, prefixLen - read)
                if (n <= 0) break
                read += n
            }
            val header = if (read == prefixLen) prefix else prefix.copyOf(read)
            if (!JpegInspector.isHeic(header)) return null

            val meta = findBox(header, 0, header.size, "meta") ?: return null
            val metaStart = meta.start + 4
            if (metaStart > meta.end) return null
            val iinf = findBox(header, metaStart, meta.end, "iinf") ?: return null
            val iloc = findBox(header, metaStart, meta.end, "iloc") ?: return null
            val itemId = heicExifItemId(header, iinf.start, iinf.end) ?: return null
            val extent = heicItemExtent(header, iloc.start, iloc.end, itemId) ?: return null
            val offset = extent.first
            val length = extent.second
            if (offset < 0 || length <= 0 || offset + length > fileLength) return null

            val payload: ByteArray
            if (offset + length <= header.size) {
                payload = header.copyOfRange(offset.toInt(), (offset + length).toInt())
            } else {
                raf.seek(offset)
                val toRead = minOf(length, 262144L).toInt()
                val buf = ByteArray(toRead)
                var got = 0
                while (got < toRead) {
                    val n = raf.read(buf, got, toRead - got)
                    if (n <= 0) break
                    got += n
                }
                payload = if (got == toRead) buf else buf.copyOf(got)
            }

            var tiff = -1
            val searchEnd = minOf(payload.size, 64)
            var i = 0
            while (i + 4 <= payload.size && i < searchEnd) {
                val p = payload
                val ii = p[i] == 0x49.toByte() && p[i + 1] == 0x49.toByte() &&
                    p[i + 2] == 0x2A.toByte() && p[i + 3] == 0x00.toByte()
                val mm = p[i] == 0x4D.toByte() && p[i + 1] == 0x4D.toByte() &&
                    p[i + 2] == 0x00.toByte() && p[i + 3] == 0x2A.toByte()
                if (ii || mm) {
                    tiff = i
                    break
                }
                i++
            }
            if (tiff < 0) return null
            return parseTiffDate(payload, tiff)
        } catch (_: Exception) {
            return null
        } finally {
            try {
                raf?.close()
            } catch (_: Exception) {
            }
        }
    }

    private class Box(val type: String, val start: Int, val end: Int)

    private fun nextBox(b: ByteArray, off: Int, limit: Int): Box? {
        if (off + 8 > limit) return null
        var size = u32be(b, off)
        val type = String(b, off + 4, 4, Charsets.US_ASCII)
        var contentStart = off + 8
        if (size == 1L) {
            if (off + 16 > limit) return null
            val hi = u32be(b, off + 8)
            val lo = u32be(b, off + 12)
            size = (hi shl 32) or lo
            contentStart = off + 16
        } else if (size == 0L) {
            size = (limit - off).toLong()
        }
        if (size < 8 || off + size > limit.toLong()) return null
        return Box(type, contentStart, (off + size).toInt())
    }

    private fun findBox(b: ByteArray, start: Int, end: Int, type: String): Box? {
        var off = start
        while (off < end) {
            val box = nextBox(b, off, end) ?: return null
            if (box.type == type) return box
            off = box.end
        }
        return null
    }

    private fun heicExifItemId(b: ByteArray, iinfStart: Int, iinfEnd: Int): Int? {
        try {
            if (iinfStart + 4 > iinfEnd) return null
            val version = b[iinfStart].toInt() and 0xFF
            var p = iinfStart + 4
            val count: Int
            if (version == 0) {
                if (p + 2 > iinfEnd) return null
                count = ((b[p].toInt() and 0xFF) shl 8) or (b[p + 1].toInt() and 0xFF)
                p += 2
            } else {
                if (p + 4 > iinfEnd) return null
                count = u32be(b, p).toInt()
                p += 4
            }
            var i = 0
            while (i < count && p < iinfEnd) {
                val box = nextBox(b, p, iinfEnd) ?: return null
                if (box.type == "infe" && box.start + 12 <= box.end) {
                    val infeVersion = b[box.start].toInt() and 0xFF
                    if (infeVersion >= 2) {
                        val itemId = ((b[box.start + 4].toInt() and 0xFF) shl 8) or
                            (b[box.start + 5].toInt() and 0xFF)
                        val itemType = String(b, box.start + 8, 4, Charsets.US_ASCII)
                        if (itemType == "Exif") return itemId
                    }
                }
                p = box.end
                i++
            }
        } catch (_: Exception) {
        }
        return null
    }

    private fun heicItemExtent(b: ByteArray, ilocStart: Int, ilocEnd: Int, itemId: Int): Pair<Long, Long>? {
        try {
            if (ilocStart + 8 > ilocEnd) return null
            val version = b[ilocStart].toInt() and 0xFF
            var p = ilocStart + 4
            val sizes = b[p].toInt() and 0xFF
            val sizes2 = b[p + 1].toInt() and 0xFF
            p += 2
            val offsetSize = sizes shr 4
            val lengthSize = sizes and 0x0F
            val baseOffsetSize = sizes2 shr 4
            val indexSize = if (version >= 1) sizes2 and 0x0F else 0

            val itemCount: Int
            if (version < 2) {
                if (p + 2 > ilocEnd) return null
                itemCount = ((b[p].toInt() and 0xFF) shl 8) or (b[p + 1].toInt() and 0xFF)
                p += 2
            } else {
                if (p + 4 > ilocEnd) return null
                itemCount = u32be(b, p).toInt()
                p += 4
            }

            var i = 0
            while (i < itemCount && p < ilocEnd) {
                val id: Int
                if (version < 2) {
                    if (p + 2 > ilocEnd) return null
                    id = ((b[p].toInt() and 0xFF) shl 8) or (b[p + 1].toInt() and 0xFF)
                    p += 2
                } else {
                    if (p + 4 > ilocEnd) return null
                    id = u32be(b, p).toInt()
                    p += 4
                }
                if (version >= 1) p += 2
                if (p + 2 > ilocEnd) return null
                p += 2
                val baseOffset = readSizedInt(b, p, baseOffsetSize)
                p += baseOffsetSize
                if (baseOffset == null || p + 2 > ilocEnd) return null
                val extentCount = ((b[p].toInt() and 0xFF) shl 8) or (b[p + 1].toInt() and 0xFF)
                p += 2
                var e = 0
                while (e < extentCount && p < ilocEnd) {
                    if (version >= 1 && indexSize > 0) p += indexSize
                    val extentOffset = readSizedInt(b, p, offsetSize)
                    p += offsetSize
                    val extentLength = readSizedInt(b, p, lengthSize)
                    p += lengthSize
                    if (extentOffset == null || extentLength == null) return null
                    if (id == itemId) return (baseOffset + extentOffset) to extentLength
                    e++
                }
                i++
            }
        } catch (_: Exception) {
        }
        return null
    }

    private fun readSizedInt(b: ByteArray, p: Int, size: Int): Long? {
        if (size == 0) return 0L
        if (p < 0 || size > 8 || p + size > b.size) return null
        var value = 0L
        for (i in 0 until size) {
            value = (value shl 8) or (b[p + i].toLong() and 0xFF)
            if (value < 0) return null
        }
        return value
    }

    private fun u32be(b: ByteArray, p: Int): Long =
        ((b[p].toLong() and 0xFF) shl 24) or
            ((b[p + 1].toLong() and 0xFF) shl 16) or
            ((b[p + 2].toLong() and 0xFF) shl 8) or
            (b[p + 3].toLong() and 0xFF)

    private fun u16(b: ByteArray, p: Int, little: Boolean): Int =
        if (little) {
            (b[p].toInt() and 0xFF) or ((b[p + 1].toInt() and 0xFF) shl 8)
        } else {
            ((b[p].toInt() and 0xFF) shl 8) or (b[p + 1].toInt() and 0xFF)
        }

    private fun u32(b: ByteArray, p: Int, little: Boolean): Long =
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
}
