package com.photoalbum.photo_gallery.data.metadata

import java.io.File

/** One JPEG marker segment. [dataStart]/[dataLength] exclude marker and length. */
internal class JpegSegment(
    val marker: Int,
    val dataStart: Int,
    val dataLength: Int,
    val end: Int,
)

/**
 * Iterates JPEG segments after SOI. Stops at SOS, after a SOF segment, or
 * when a segment is cut short. A truncated segment is still yielded with
 * [JpegSegment.end] past the end of the buffer, so callers can ask for more.
 */
internal fun jpegSegments(header: ByteArray): Sequence<JpegSegment> = sequence {
    if (!JpegInspector.isJpeg(header)) return@sequence
    var off = 2
    while (off + 4 <= header.size) {
        if ((header[off].toInt() and 0xFF) != 0xFF) {
            off++
            continue
        }
        val marker = header[off + 1].toInt() and 0xFF
        if (marker == 0xFF) {
            off++
            continue
        }
        if (marker == 0xD8 || marker == 0xD9) {
            off += 2
            continue
        }
        if (marker == 0xDA) return@sequence
        if (marker in 0xD0..0xD7) {
            off += 2
            continue
        }
        val segLen = ((header[off + 2].toInt() and 0xFF) shl 8) or
            (header[off + 3].toInt() and 0xFF)
        if (segLen < 2) return@sequence
        val segEnd = off + 2 + segLen
        yield(JpegSegment(marker, off + 4, segLen - 2, segEnd))
        if (segEnd > header.size) return@sequence
        if (JpegInspector.isSof(marker)) return@sequence
        off = segEnd
    }
}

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
        var orientation = 1
        for (seg in jpegSegments(header)) {
            if (seg.marker == 0xE1) {
                val found = parseOrientation(header, seg.dataStart, seg.dataLength)
                if (found != 1) orientation = found
            } else if (isSof(seg.marker)) {
                val dims = dimensionsAt(header, seg.dataStart) ?: return null
                return if (orientation in 5..8) {
                    Dimensions(dims.height, dims.width)
                } else {
                    dims
                }
            }
        }
        return null
    }

    /** Raw pixel dimensions from the JPEG SOF segment. No orientation swap. */
    fun jpegDimensionsRaw(bytes: ByteArray): Dimensions? {
        for (seg in jpegSegments(bytes)) {
            if (isSof(seg.marker)) return dimensionsAt(bytes, seg.dataStart)
        }
        return null
    }

    /** EXIF orientation from the first non-identity APP1 Exif segment. */
    fun readOrientation(file: File): Int {
        val header = FileBytes.readPrefix(file, 65536) ?: return 1
        for (seg in jpegSegments(header)) {
            if (seg.marker == 0xE1) {
                val orientation = parseOrientation(header, seg.dataStart, seg.dataLength)
                if (orientation != 1) return orientation
            }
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
            if (length < 14 || start < 0 || start + 14 > b.size) return 1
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
        for (seg in jpegSegments(header)) {
            if (seg.marker != 0xE1) continue
            if (seg.end > header.size) return ThumbScan(null, true)
            val result = thumbFromApp1(header, seg.dataStart, seg.dataLength)
            if (result.thumb != null) return result
            if (result.needMore) return ThumbScan(null, true)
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

    internal fun isSof(marker: Int): Boolean =
        marker in 0xC0..0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC

    private fun dimensionsAt(b: ByteArray, dataStart: Int): Dimensions? {
        if (dataStart + 5 > b.size) return null
        val h = ((b[dataStart + 1].toInt() and 0xFF) shl 8) or (b[dataStart + 2].toInt() and 0xFF)
        val w = ((b[dataStart + 3].toInt() and 0xFF) shl 8) or (b[dataStart + 4].toInt() and 0xFF)
        if (w <= 0 || h <= 0) return null
        return Dimensions(w, h)
    }
}
