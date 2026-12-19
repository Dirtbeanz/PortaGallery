package com.photoalbum.photo_gallery.data.metadata

import java.io.File

/**
 * Pure JPEG/HEIC header inspection: display dimensions, EXIF orientation,
 * and the embedded EXIF thumbnail. Port of the Flutter PhotoService logic.
 */
object JpegInspector {

    data class Dimensions(val width: Int, val height: Int)

    class EmbeddedThumbnail(
        val bytes: ByteArray,
        val width: Int,
        val height: Int,
        val orientation: Int,
    )

    private val HEIC_BRANDS =
        setOf("heic", "heix", "mif1", "msf1", "heif", "hevc", "hevx")

    fun isJpeg(bytes: ByteArray): Boolean =
        bytes.size >= 2 && (bytes[0].toInt() and 0xFF) == 0xFF && (bytes[1].toInt() and 0xFF) == 0xD8

    fun isHeic(bytes: ByteArray): Boolean {
        if (bytes.size < 12) return false
        if (String(bytes, 4, 4, Charsets.US_ASCII) != "ftyp") return false
        val major = String(bytes, 8, 4, Charsets.US_ASCII)
        return major in HEIC_BRANDS
    }

    /** Display dimensions: raw JPEG size with EXIF orientation 5..8 swapped. */
    fun readDimensions(file: File): Dimensions? {
        val header = FileBytes.readPrefix(file, 65536) ?: return null
        return dimensionsFromJpeg(header)
    }

    fun dimensionsFromJpeg(header: ByteArray): Dimensions? {
        if (!isJpeg(header) || header.size < 12) return null
        var off = 2
        var orientation = 1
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
            if (marker == 0xE1 && off + 2 + len <= header.size) {
                val found = parseOrientation(header, off + 4, len - 2)
                if (found != 1) orientation = found
            }
            if (isSof(marker)) {
                val dims = dimensionsAt(header, off) ?: break
                return if (orientation in 5..8) {
                    Dimensions(dims.height, dims.width)
                } else {
                    dims
                }
            }
            off += 2 + len
        }
        return null
    }

    /** Raw pixel dimensions from the JPEG SOF segment. No orientation swap. */
    fun jpegDimensionsRaw(bytes: ByteArray): Dimensions? {
        if (!isJpeg(bytes) || bytes.size < 4) return null
        var off = 2
        while (off + 9 < bytes.size) {
            if ((bytes[off].toInt() and 0xFF) != 0xFF) {
                off++
                continue
            }
            val marker = bytes[off + 1].toInt() and 0xFF
            if (marker == 0xD8 || marker == 0xD9) {
                off += 2
                continue
            }
            if (marker == 0xDA) break
            if (marker in 0xD0..0xD7) {
                off += 2
                continue
            }
            if (off + 3 >= bytes.size) break
            val len = ((bytes[off + 2].toInt() and 0xFF) shl 8) or
                (bytes[off + 3].toInt() and 0xFF)
            if (len < 2) break
            if (isSof(marker)) {
                val dims = dimensionsAt(bytes, off)
                if (dims != null && dims.width > 0 && dims.height > 0) return dims
                break
            }
            off += 2 + len
        }
        return null
    }

    /** EXIF orientation from the first non-identity APP1 Exif segment. */
    fun readOrientation(file: File): Int {
        val header = FileBytes.readPrefix(file, 65536) ?: return 1
        if (!isJpeg(header) || header.size < 12) return 1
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
                val orientation = parseOrientation(header, off + 4, len - 2)
                if (orientation != 1) return orientation
            }
            off += 2 + len
        }
        return 1
    }

    /** Reads the IFD1 JPEG thumbnail embedded in the EXIF APP1 block. */
    fun readEmbeddedThumbnail(file: File): EmbeddedThumbnail? {
        val small = FileBytes.readPrefix(file, 65536) ?: return null
        val quick = scanThumb(small)
        if (quick.thumb != null) return quick.thumb
        if (!quick.needMore) return null
        val large = FileBytes.readPrefix(file, 262144) ?: return null
        return scanThumb(large).thumb
    }

    /** Parses orientation from APP1 Exif payload starting after the marker. */
    fun parseOrientation(b: ByteArray, start: Int, length: Int): Int {
        try {
            if (start < 0 || length < 14 || start + 14 > b.size) return 1
            if (!hasExifHeader(b, start)) return 1
            val tiff = start + 6
            val little = b[tiff] == 0x49.toByte()
            if (u16(b, tiff + 2, little) != 0x002A) return 1
            val ifd0Long = tiff + u32(b, tiff + 4, little)
            if (ifd0Long < 0 || ifd0Long + 2 > b.size) return 1
            val ifd0 = ifd0Long.toInt()
            val count = u16(b, ifd0, little)
            var ifd = ifd0 + 2
            var i = 0
            while (i < count && ifd + 12 <= b.size) {
                val tag = u16(b, ifd, little)
                val type = u16(b, ifd + 2, little)
                val cnt = u32(b, ifd + 4, little)
                if (tag == 0x0112 && type == 3 && cnt == 1L) {
                    return u16(b, ifd + 8, little)
                }
                ifd += 12
                i++
            }
        } catch (_: Exception) {
        }
        return 1
    }

    private class ThumbScan(val thumb: EmbeddedThumbnail?, val needMore: Boolean)

    private fun scanThumb(header: ByteArray): ThumbScan {
        if (header.size < 16 || !isJpeg(header)) return ThumbScan(null, false)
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
            val segLen = ((header[off + 2].toInt() and 0xFF) shl 8) or
                (header[off + 3].toInt() and 0xFF)
            if (segLen < 2) break
            val segmentEnd = off + 2 + segLen
            if (marker == 0xE1) {
                if (segmentEnd > header.size) return ThumbScan(null, true)
                val result = thumbFromApp1(header, off + 4, segLen - 2)
                if (result.thumb != null) return result
                if (result.needMore) return ThumbScan(null, true)
            }
            if (isSof(marker)) break
            off = segmentEnd
        }
        return ThumbScan(null, false)
    }

    private fun thumbFromApp1(b: ByteArray, start: Int, length: Int): ThumbScan {
        try {
            if (length < 14 || start + 8 > b.size) return ThumbScan(null, false)
            if (!hasExifHeader(b, start)) return ThumbScan(null, false)
            val tiff = start + 6
            val little = b[tiff] == 0x49.toByte()
            val tag = u16(b, tiff + 2, little)
            if (tag != 0x002A && tag != 0x2A00) return ThumbScan(null, false)
            val ifd0Long = tiff + u32(b, tiff + 4, little)
            if (ifd0Long < 0 || ifd0Long + 2 > b.size) return ThumbScan(null, false)
            val ifd0 = ifd0Long.toInt()
            val count0 = u16(b, ifd0, little)
            val nextOffsetLong = ifd0 + 2L + count0 * 12L
            if (nextOffsetLong + 4 > b.size) return ThumbScan(null, false)
            val ifd1Offset = u32(b, nextOffsetLong.toInt(), little)
            if (ifd1Offset == 0L) return ThumbScan(null, false)
            val ifd1Long = tiff + ifd1Offset
            if (ifd1Long < 0 || ifd1Long + 2 > b.size) return ThumbScan(null, false)
            val ifd1 = ifd1Long.toInt()
            val count1 = u16(b, ifd1, little)
            var entry = ifd1 + 2
            var thumbOffset: Long? = null
            var thumbLength: Long? = null
            var i = 0
            while (i < count1 && entry + 12 <= b.size) {
                val t = u16(b, entry, little)
                if (t == 0x0201) thumbOffset = u32(b, entry + 8, little)
                if (t == 0x0202) thumbLength = u32(b, entry + 8, little)
                entry += 12
                i++
            }
            if (thumbOffset == null || thumbLength == null) {
                return ThumbScan(null, false)
            }
            val beginLong = tiff + thumbOffset
            val endLong = beginLong + thumbLength
            if (endLong > b.size) return ThumbScan(null, true)
            if (thumbLength < 100 || beginLong < 0) return ThumbScan(null, false)
            val thumb = b.copyOfRange(beginLong.toInt(), endLong.toInt())
            if (thumb.size < 4 || !isJpeg(thumb)) return ThumbScan(null, false)
            val dims = jpegDimensionsRaw(thumb) ?: return ThumbScan(null, false)
            val orientation = parseOrientation(b, start, length)
            return ThumbScan(
                EmbeddedThumbnail(thumb, dims.width, dims.height, orientation),
                false,
            )
        } catch (_: Exception) {
            return ThumbScan(null, false)
        }
    }

    private fun hasExifHeader(b: ByteArray, start: Int): Boolean =
        b[start] == 0x45.toByte() && b[start + 1] == 0x78.toByte() &&
            b[start + 2] == 0x69.toByte() && b[start + 3] == 0x66.toByte()

    private fun isSof(marker: Int): Boolean =
        marker in 0xC0..0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC

    private fun dimensionsAt(b: ByteArray, off: Int): Dimensions? {
        if (off + 9 > b.size) return null
        val h = ((b[off + 5].toInt() and 0xFF) shl 8) or (b[off + 6].toInt() and 0xFF)
        val w = ((b[off + 7].toInt() and 0xFF) shl 8) or (b[off + 8].toInt() and 0xFF)
        if (w <= 0 || h <= 0) return null
        return Dimensions(w, h)
    }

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
