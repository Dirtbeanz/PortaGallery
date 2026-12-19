package com.photoalbum.photo_gallery.data.metadata

import java.io.File
import java.time.LocalDateTime
import java.util.Locale

/** Camera metadata for the viewer info panel. Same fields as the Flutter PhotoMetadata. */
data class PhotoMetadata(
    val width: Int? = null,
    val height: Int? = null,
    val dateTaken: LocalDateTime? = null,
    val cameraMake: String? = null,
    val cameraModel: String? = null,
    val iso: String? = null,
    val aperture: String? = null,
    val shutterSpeed: String? = null,
    val focalLength: String? = null,
    val gpsLatitude: Double? = null,
    val gpsLongitude: Double? = null,
) {
    val dimensionsLabel: String
        get() = if (width == null || height == null) "Unknown" else "$width × $height"
}

/** Reads camera EXIF tags from a JPEG APP1 Exif block (first 64 KB). */
object ExifTags {
    fun read(file: File): PhotoMetadata {
        if (!file.isFile) return PhotoMetadata()
        return try {
            val header = FileBytes.readPrefix(file, 65536) ?: return PhotoMetadata()
            if (!JpegInspector.isJpeg(header)) return PhotoMetadata()
            parseJpeg(header)
        } catch (_: Exception) {
            PhotoMetadata()
        }
    }

    fun parseJpeg(header: ByteArray): PhotoMetadata {
        var result = PhotoMetadata()
        for (seg in jpegSegments(header)) {
            if (seg.marker != 0xE1) continue
            if (seg.end > header.size) break
            val parsed = parseApp1(header, seg.dataStart, seg.dataLength)
            if (parsed != null) {
                result = parsed
                break
            }
        }
        val dims = JpegInspector.dimensionsFromJpeg(header)
        return if (result.width == null || result.height == null) {
            result.copy(
                width = result.width ?: dims?.width,
                height = result.height ?: dims?.height,
            )
        } else {
            result
        }
    }

    private fun parseApp1(b: ByteArray, start: Int, length: Int): PhotoMetadata? {
        if (length < 14 || start < 0 || start + 14 > b.size) return null
        if (!hasExifHeader(b, start)) return null
        val tiff = start + 6
        val little = b[tiff] == 0x49.toByte()
        if (u16(b, tiff + 2, little) != 0x002A) return null
        val reader = Tiff(b, tiff, little)
        val ifd0 = reader.entries(u32(b, tiff + 4, little)) ?: return null
        val exifOffset = ifd0.firstOrNull { it.tag == 0x8769 }?.let { reader.uint(it) }
        val gpsOffset = ifd0.firstOrNull { it.tag == 0x8825 }?.let { reader.uint(it) }
        val exif = exifOffset?.let { reader.entries(it) }.orEmpty()
        val gps = gpsOffset?.let { reader.entries(it) }.orEmpty()

        fun exifEntry(tag: Int) = exif.firstOrNull { it.tag == tag }

        val make = ifd0.firstOrNull { it.tag == 0x010F }?.let { reader.ascii(it) }
        val model = ifd0.firstOrNull { it.tag == 0x0110 }?.let { reader.ascii(it) }
        val iso = exifEntry(0x8827)?.let { reader.uint(it)?.toString() }
        val aperture = exifEntry(0x829D)?.let { reader.rationals(it) }?.firstOrNull()
            ?.let { formatAperture(it.first, it.second) }
        val shutter = exifEntry(0x829A)?.let { reader.rationals(it) }?.firstOrNull()
            ?.let { formatShutter(it.first, it.second) }
        val focal = exifEntry(0x920A)?.let { reader.rationals(it) }?.firstOrNull()
            ?.let { formatFocal(it.first, it.second) }
        val width = exifEntry(0xA002)?.let { reader.uint(it)?.toInt() }?.takeIf { it > 0 }
        val height = exifEntry(0xA003)?.let { reader.uint(it)?.toInt() }?.takeIf { it > 0 }

        val latParts = gps.firstOrNull { it.tag == 0x0002 }?.let { reader.rationals(it) }
        val lonParts = gps.firstOrNull { it.tag == 0x0004 }?.let { reader.rationals(it) }
        var lat = latParts?.let { dms(it, gps.firstOrNull { e -> e.tag == 0x0001 }?.let { e -> reader.ascii(e) }) }
        var lon = lonParts?.let { dms(it, gps.firstOrNull { e -> e.tag == 0x0003 }?.let { e -> reader.ascii(e) }) }
        if (lat == null || lon == null || lat !in -90.0..90.0 || lon !in -180.0..180.0 || (lat == 0.0 && lon == 0.0)) {
            lat = null
            lon = null
        }
        return PhotoMetadata(
            width = width,
            height = height,
            dateTaken = ExifDates.parseTiffDate(b, tiff),
            cameraMake = make,
            cameraModel = model,
            iso = iso,
            aperture = aperture,
            shutterSpeed = shutter,
            focalLength = focal,
            gpsLatitude = lat,
            gpsLongitude = lon,
        )
    }

    private data class Entry(val tag: Int, val type: Int, val count: Int, val valuePos: Int)

    private class Tiff(private val b: ByteArray, private val base: Int, private val little: Boolean) {
        private fun typeSize(type: Int): Int = when (type) {
            1, 2, 6, 7 -> 1
            3, 8 -> 2
            4, 9, 11 -> 4
            5, 10, 12 -> 8
            else -> 1
        }

        fun entries(offset: Long): List<Entry>? {
            if (offset < 0 || offset > Int.MAX_VALUE) return null
            val ifdLong = base.toLong() + offset
            if (ifdLong < 0 || ifdLong + 2 > b.size) return null
            val ifd = ifdLong.toInt()
            val count = u16(b, ifd, little)
            val out = ArrayList<Entry>(count)
            var e = ifd + 2
            var i = 0
            while (i < count && e + 12 <= b.size) {
                out.add(Entry(u16(b, e, little), u16(b, e + 2, little), u32(b, e + 4, little).toInt(), e + 8))
                e += 12
                i++
            }
            return out
        }

        private fun dataStart(entry: Entry): Int? {
            val size = typeSize(entry.type).toLong() * entry.count
            if (size <= 4) return entry.valuePos
            val off = base.toLong() + u32(b, entry.valuePos, little)
            if (off < 0 || off >= b.size) return null
            return off.toInt()
        }

        fun uint(entry: Entry): Long? {
            val pos = dataStart(entry) ?: return null
            return try {
                when (entry.type) {
                    3 -> u16(b, pos, little).toLong()
                    4 -> u32(b, pos, little)
                    1 -> (b[pos].toInt() and 0xFF).toLong()
                    else -> null
                }
            } catch (_: Exception) {
                null
            }
        }

        fun ascii(entry: Entry): String? {
            if (entry.type != 2) return null
            val pos = dataStart(entry) ?: return null
            val end = (pos + entry.count).coerceAtMost(b.size)
            if (pos < 0 || pos >= end) return null
            var len = 0
            while (pos + len < end && b[pos + len] != 0.toByte()) len++
            val text = String(b, pos, len, Charsets.US_ASCII).trim()
            return text.ifEmpty { null }
        }

        fun rationals(entry: Entry): List<Pair<Long, Long>>? {
            if (entry.type != 5 && entry.type != 10) return null
            val pos = dataStart(entry) ?: return null
            val out = ArrayList<Pair<Long, Long>>(entry.count)
            var p = pos
            for (i in 0 until entry.count) {
                if (p < 0 || p + 8 > b.size) return null
                val n = u32(b, p, little)
                val d = u32(b, p + 4, little)
                if (d != 0L) out.add(n to d)
                p += 8
            }
            return out.ifEmpty { null }
        }
    }

    private fun formatDecimal(value: Double, decimals: Int): String =
        String.format(Locale.US, "%.${decimals}f", value).trimEnd('0').trimEnd('.')

    private fun formatAperture(num: Long, den: Long): String? {
        if (den == 0L || num <= 0) return null
        return "f/" + formatDecimal(num.toDouble() / den, 1)
    }

    private fun formatShutter(num: Long, den: Long): String? {
        if (den == 0L || num <= 0) return null
        val seconds = num.toDouble() / den
        if (seconds < 1.0) return "1/${Math.round(den.toDouble() / num)} s"
        return formatDecimal(seconds, 1) + " s"
    }

    private fun formatFocal(num: Long, den: Long): String? {
        if (den == 0L || num <= 0) return null
        return formatDecimal(num.toDouble() / den, 1) + " mm"
    }

    private fun dms(parts: List<Pair<Long, Long>>, ref: String?): Double? {
        if (parts.size < 3) return null
        var value = 0.0
        var divisor = 1.0
        for ((n, d) in parts.take(3)) {
            if (d == 0L) return null
            value += (n.toDouble() / d) / divisor
            divisor *= 60.0
        }
        val r = ref?.trim()?.uppercase(Locale.US).orEmpty()
        if (r.startsWith("S") || r.startsWith("W")) value = -value
        return value
    }
}
