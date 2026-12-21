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

    /** Display dimensions for JPEG, HEIC/HEIF, and TIFF-based RAW, with orientation applied. */
    fun readDimensions(file: File): Dimensions? {
        val header = FileBytes.readPrefix(file, 65536) ?: return null
        if (isJpeg(header)) return dimensionsFromJpeg(header)
        if (isHeic(header)) {
            val large = FileBytes.readPrefix(file, 1024 * 1024) ?: return null
            return dimensionsFromHeic(large)
        }
        return dimensionsFromTiffRaw(header)
    }

    /** HEIC/HEIF primary image size from ispe/irot, swapped for EXIF orientation 5..8. */
    fun dimensionsFromHeic(header: ByteArray): Dimensions? {
        if (!isHeic(header)) return null
        try {
            val meta = HeicBoxes.find(header, 0, header.size, "meta") ?: return null
            val metaStart = meta.start + 4
            if (metaStart > meta.end) return null
            val iprp = HeicBoxes.find(header, metaStart, meta.end, "iprp") ?: return null
            val ipco = HeicBoxes.find(header, iprp.start, iprp.end, "ipco") ?: return null

            val props = mutableListOf<HeicProp>()
            var pos = ipco.start
            while (pos < ipco.end) {
                val box = HeicBoxes.next(header, pos, ipco.end) ?: break
                var prop = HeicProp(box.type)
                if (box.type == "ispe" && box.start + 12 <= box.end) {
                    val w = u32be(header, box.start + 4)
                    val h = u32be(header, box.start + 8)
                    if (w in 1..Int.MAX_VALUE.toLong() && h in 1..Int.MAX_VALUE.toLong()) {
                        prop = HeicProp(box.type, w.toInt(), h.toInt())
                    }
                } else if (box.type == "irot" && box.start < box.end) {
                    prop = HeicProp(box.type, rotation = header[box.start].toInt() and 0x03)
                }
                props.add(prop)
                pos = box.end
            }

            val primaryId = heicPrimaryItemId(header, meta)
            var associated: List<Int>? = null
            val ipma = HeicBoxes.find(header, iprp.start, iprp.end, "ipma")
            if (ipma != null && ipma.start + 8 <= ipma.end) {
                val version = header[ipma.start].toInt() and 0xFF
                val flags = ((header[ipma.start + 1].toInt() and 0xFF) shl 16) or
                    ((header[ipma.start + 2].toInt() and 0xFF) shl 8) or
                    (header[ipma.start + 3].toInt() and 0xFF)
                var p = ipma.start + 4
                val count = u32be(header, p)
                p += 4
                var i = 0L
                while (i < count && p < ipma.end) {
                    val id: Int
                    if (version < 1) {
                        if (p + 2 > ipma.end) break
                        id = u16(header, p, little = false)
                        p += 2
                    } else {
                        if (p + 4 > ipma.end) break
                        id = u32be(header, p).toInt()
                        p += 4
                    }
                    if (p >= ipma.end) break
                    val assocCount = header[p].toInt() and 0xFF
                    p++
                    val itemProps = mutableListOf<Int>()
                    var truncated = false
                    var a = 0
                    while (a < assocCount) {
                        if ((flags and 1) != 0) {
                            if (p + 2 > ipma.end) {
                                truncated = true
                                break
                            }
                            itemProps.add(u16(header, p, little = false) and 0x7FFF)
                            p += 2
                        } else {
                            if (p + 1 > ipma.end) {
                                truncated = true
                                break
                            }
                            itemProps.add((header[p].toInt() and 0xFF) and 0x7F)
                            p++
                        }
                        a++
                    }
                    if (truncated) break
                    if ((primaryId != null && id == primaryId) || (primaryId == null && i == 0L)) {
                        associated = itemProps
                        break
                    }
                    i++
                }
            }

            var ispe: HeicProp? = null
            var rotation: HeicProp? = null
            val indices = associated ?: (1..props.size).toList()
            for (index in indices) {
                val prop = props.getOrNull(index - 1) ?: continue
                if (ispe == null && prop.type == "ispe" && prop.width > 0 && prop.height > 0) {
                    ispe = prop
                }
                if (rotation == null && prop.type == "irot") rotation = prop
            }
            val size = ispe ?: return null
            val exifOrientation = heicExifOrientation(header, meta)
            var width = size.width
            var height = size.height
            if (exifOrientation in 5..8 || (rotation != null && rotation.rotation % 2 == 1)) {
                val swap = width
                width = height
                height = swap
            }
            return Dimensions(width, height)
        } catch (_: Exception) {
            return null
        }
    }

    /** TIFF-based RAW (DNG, CR2, NEF, ARW, ORF) size, swapped for EXIF orientation 5..8. */
    fun dimensionsFromTiffRaw(header: ByteArray): Dimensions? {
        if (header.size < 8) return null
        try {
            val little: Boolean
            if (header[0] == 0x49.toByte() && header[1] == 0x49.toByte()) {
                little = true
            } else if (header[0] == 0x4D.toByte() && header[1] == 0x4D.toByte()) {
                little = false
            } else {
                return null
            }
            val magic = u16(header, 2, little)
            if (magic != 0x002A && magic != 0x4F52 && magic != 0x5352) return null
            val ifd0 = rawTiffIfd(header, u32(header, 4, little), little)
            if (ifd0.isEmpty()) return null

            var best: Dimensions? = null
            fun consider(dims: Dimensions?) {
                if (dims == null) return
                val current = best
                if (current == null ||
                    dims.width.toLong() * dims.height > current.width.toLong() * current.height
                ) {
                    best = dims
                }
            }
            consider(rawTiffIfdDimensions(header, ifd0, little))

            var orientation = 1
            for (e in ifd0) {
                when (e.tag) {
                    0x0112 -> {
                        val value = rawTiffEntryUInt(header, e, little)
                        if (value != null && value in 1..8) orientation = value.toInt()
                    }
                    0x8769 -> {
                        val offset = rawTiffEntryUInt(header, e, little)
                        if (offset != null) {
                            val exif = rawTiffIfd(header, offset, little)
                            var w: Long? = null
                            var h: Long? = null
                            for (x in exif) {
                                if (x.tag == 0xA002) {
                                    w = rawTiffEntryUInt(header, x, little)
                                } else if (x.tag == 0xA003) {
                                    h = rawTiffEntryUInt(header, x, little)
                                }
                            }
                            val ww = w
                            val hh = h
                            if (ww != null && hh != null) consider(checkedDimensions(ww, hh))
                        }
                    }
                    0x014A -> {
                        if (e.count == 1L) {
                            val subOffset = u32(header, e.valuePos, little)
                            consider(
                                rawTiffIfdDimensions(
                                    header, rawTiffIfd(header, subOffset, little), little,
                                ),
                            )
                        } else {
                            val arrayOffset = u32(header, e.valuePos, little)
                            val subCount = minOf(e.count, 8L)
                            var i = 0L
                            while (i < subCount) {
                                val entryPos = arrayOffset + i * 4
                                if (entryPos + 4 > header.size.toLong()) break
                                val subOffset = u32(header, entryPos.toInt(), little)
                                consider(
                                    rawTiffIfdDimensions(
                                        header, rawTiffIfd(header, subOffset, little), little,
                                    ),
                                )
                                i++
                            }
                        }
                    }
                }
            }
            val result = best ?: return null
            return if (orientation in 5..8) {
                Dimensions(result.height, result.width)
            } else {
                result
            }
        } catch (_: Exception) {
            return null
        }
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
        if (length < 14 || start < 0 || start + 14 > b.size) return 1
        if (!hasExifHeader(b, start)) return 1
        return tiffOrientation(b, start + 6)
    }

    private class HeicProp(
        val type: String,
        val width: Int = 0,
        val height: Int = 0,
        val rotation: Int = 0,
    )

    private class RawTiffEntry(
        val tag: Int,
        val type: Int,
        val count: Long,
        val valuePos: Int,
    )

    private fun tiffOrientation(b: ByteArray, tiff: Int): Int {
        try {
            if (tiff < 0 || tiff + 8 > b.size) return 1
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
                    val value = u16(b, ifd + 8, little)
                    return if (value in 1..8) value else 1
                }
                ifd += 12
                i++
            }
        } catch (_: Exception) {
        }
        return 1
    }

    private fun heicPrimaryItemId(b: ByteArray, meta: HeicBoxes.Box): Int? {
        val pitm = HeicBoxes.find(b, meta.start + 4, meta.end, "pitm") ?: return null
        if (pitm.start + 6 > pitm.end) return null
        val version = b[pitm.start].toInt() and 0xFF
        if (version == 0) return u16(b, pitm.start + 4, little = false)
        if (pitm.start + 8 > pitm.end) return null
        return u32be(b, pitm.start + 4).toInt()
    }

    private fun heicExifOrientation(b: ByteArray, meta: HeicBoxes.Box): Int {
        val metaStart = meta.start + 4
        val iinf = HeicBoxes.find(b, metaStart, meta.end, "iinf") ?: return 1
        val iloc = HeicBoxes.find(b, metaStart, meta.end, "iloc") ?: return 1
        val itemId = HeicBoxes.exifItemId(b, iinf.start, iinf.end) ?: return 1
        val extent = HeicBoxes.itemExtent(b, iloc.start, iloc.end, itemId) ?: return 1
        val offset = extent.first
        val length = extent.second
        if (offset < 0L || length <= 0L || offset > b.size.toLong() ||
            length > b.size.toLong() - offset
        ) {
            return 1
        }
        val payload = b.copyOfRange(offset.toInt(), (offset + minOf(length, 262144L)).toInt())
        val tiff = findTiffHeader(payload)
        return if (tiff < 0) 1 else tiffOrientation(payload, tiff)
    }

    private fun rawTiffIfd(b: ByteArray, offset: Long, little: Boolean): List<RawTiffEntry> {
        if (offset < 8L || offset + 2L > b.size.toLong()) return emptyList()
        val ifd = offset.toInt()
        val count = u16(b, ifd, little)
        val out = mutableListOf<RawTiffEntry>()
        var p = ifd + 2
        var i = 0
        while (i < count && p + 12 <= b.size) {
            out.add(
                RawTiffEntry(
                    u16(b, p, little),
                    u16(b, p + 2, little),
                    u32(b, p + 4, little),
                    p + 8,
                ),
            )
            p += 12
            i++
        }
        return out
    }

    private fun rawTiffEntryUInt(b: ByteArray, e: RawTiffEntry, little: Boolean): Long? {
        if (e.count != 1L) return null
        if (e.type == 3) {
            if (e.valuePos < 0 || e.valuePos + 2 > b.size) return null
            return u16(b, e.valuePos, little).toLong()
        }
        if (e.type == 4) {
            if (e.valuePos < 0 || e.valuePos + 4 > b.size) return null
            return u32(b, e.valuePos, little)
        }
        return null
    }

    private fun checkedDimensions(width: Long, height: Long): Dimensions? =
        if (width in 1..Int.MAX_VALUE.toLong() && height in 1..Int.MAX_VALUE.toLong()) {
            Dimensions(width.toInt(), height.toInt())
        } else {
            null
        }

    private fun rawTiffIfdDimensions(
        b: ByteArray,
        entries: List<RawTiffEntry>,
        little: Boolean,
    ): Dimensions? {
        var width: Long? = null
        var height: Long? = null
        for (e in entries) {
            if (e.tag == 0x0100 && width == null) {
                width = rawTiffEntryUInt(b, e, little)
            } else if (e.tag == 0x0101 && height == null) {
                height = rawTiffEntryUInt(b, e, little)
            }
        }
        val w = width ?: return null
        val h = height ?: return null
        return checkedDimensions(w, h)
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
