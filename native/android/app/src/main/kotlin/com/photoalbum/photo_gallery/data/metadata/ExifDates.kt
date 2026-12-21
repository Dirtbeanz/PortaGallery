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
        for (seg in jpegSegments(header)) {
            if (seg.marker != 0xE1) continue
            if (seg.end > header.size) break
            val date = parseExifApp1(header, seg.dataStart, seg.dataLength)
            if (date != null) return date
        }
        return null
    }

    private fun parseExifApp1(data: ByteArray, start: Int, length: Int): LocalDateTime? {
        if (length < 14 || start < 0 || start + 14 > data.size) return null
        if (!hasExifHeader(data, start)) return null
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

            val meta = HeicBoxes.find(header, 0, header.size, "meta") ?: return null
            val metaStart = meta.start + 4
            if (metaStart > meta.end) return null
            val iinf = HeicBoxes.find(header, metaStart, meta.end, "iinf") ?: return null
            val iloc = HeicBoxes.find(header, metaStart, meta.end, "iloc") ?: return null
            val itemId = HeicBoxes.exifItemId(header, iinf.start, iinf.end) ?: return null
            val extent = HeicBoxes.itemExtent(header, iloc.start, iloc.end, itemId) ?: return null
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

            val tiff = findTiffHeader(payload)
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

}
