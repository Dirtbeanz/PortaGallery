package com.photoalbum.photo_gallery

import java.io.ByteArrayOutputStream

/** Builds synthetic JPEG, HEIC and MP4 bytes for tests. */
object TestFixtures {

    private fun concat(vararg parts: ByteArray): ByteArray {
        val out = ByteArrayOutputStream()
        for (p in parts) out.write(p)
        return out.toByteArray()
    }

    private fun be16(v: Int) = byteArrayOf(((v ushr 8) and 0xFF).toByte(), (v and 0xFF).toByte())

    private fun be32(v: Int) = byteArrayOf(
        ((v ushr 24) and 0xFF).toByte(),
        ((v ushr 16) and 0xFF).toByte(),
        ((v ushr 8) and 0xFF).toByte(),
        (v and 0xFF).toByte(),
    )

    private fun box(type: String, vararg body: ByteArray): ByteArray {
        val content = concat(*body)
        return concat(be32(content.size + 8), type.toByteArray(Charsets.US_ASCII), content)
    }

    /** TIFF block with optional IFD0 DateTime (0x0132) and Exif IFD dates. */
    fun tiff(
        little: Boolean = true,
        modification: String? = null,
        original: String? = null,
        digitized: String? = null,
    ): ByteArray {
        val exifEntries = listOfNotNull(
            original?.let { 0x9003 to it },
            digitized?.let { 0x9004 to it },
        )
        val ifd0Count = (if (modification != null) 1 else 0) + (if (exifEntries.isNotEmpty()) 1 else 0)
        val ifd0Offset = 8
        val ifd0Size = 2 + 12 * ifd0Count + 4
        val exifIfdOffset = ifd0Offset + ifd0Size
        val exifIfdSize = if (exifEntries.isEmpty()) 0 else 2 + 12 * exifEntries.size + 4
        var dataOffset = exifIfdOffset + exifIfdSize
        val modOffset = if (modification != null) {
            val o = dataOffset
            dataOffset += 20
            o
        } else {
            -1
        }
        val entryOffsets = exifEntries.map {
            val o = dataOffset
            dataOffset += 20
            o
        }
        val out = ByteArray(dataOffset)
        fun put16(pos: Int, v: Int) {
            if (little) {
                out[pos] = (v and 0xFF).toByte()
                out[pos + 1] = ((v ushr 8) and 0xFF).toByte()
            } else {
                out[pos] = ((v ushr 8) and 0xFF).toByte()
                out[pos + 1] = (v and 0xFF).toByte()
            }
        }
        fun put32(pos: Int, v: Int) {
            if (little) {
                out[pos] = (v and 0xFF).toByte()
                out[pos + 1] = ((v ushr 8) and 0xFF).toByte()
                out[pos + 2] = ((v ushr 16) and 0xFF).toByte()
                out[pos + 3] = ((v ushr 24) and 0xFF).toByte()
            } else {
                out[pos] = ((v ushr 24) and 0xFF).toByte()
                out[pos + 1] = ((v ushr 16) and 0xFF).toByte()
                out[pos + 2] = ((v ushr 8) and 0xFF).toByte()
                out[pos + 3] = (v and 0xFF).toByte()
            }
        }
        out[0] = if (little) 0x49 else 0x4D
        out[1] = out[0]
        put16(2, 0x002A)
        put32(4, ifd0Offset)
        put16(ifd0Offset, ifd0Count)
        var e = ifd0Offset + 2
        if (modification != null) {
            put16(e, 0x0132)
            put16(e + 2, 2)
            put32(e + 4, 20)
            put32(e + 8, modOffset)
            e += 12
        }
        if (exifEntries.isNotEmpty()) {
            put16(e, 0x8769)
            put16(e + 2, 4)
            put32(e + 4, 1)
            put32(e + 8, exifIfdOffset)
            e += 12
        }
        put32(e, 0)
        if (exifEntries.isNotEmpty()) {
            var x = exifIfdOffset
            put16(x, exifEntries.size)
            x += 2
            exifEntries.forEachIndexed { idx, (tag, _) ->
                put16(x, tag)
                put16(x + 2, 2)
                put32(x + 4, 20)
                put32(x + 8, entryOffsets[idx])
                x += 12
            }
            put32(x, 0)
        }
        if (modification != null) modification.toByteArray(Charsets.US_ASCII).copyInto(out, modOffset)
        exifEntries.forEachIndexed { idx, (_, date) ->
            date.toByteArray(Charsets.US_ASCII).copyInto(out, entryOffsets[idx])
        }
        return out
    }

    /** JPEG with an EXIF DateTimeOriginal and SOF dimensions. */
    fun jpegWithDateAndDimensions(
        date: String,
        width: Int,
        height: Int,
        orientation: Int = 1,
    ): ByteArray {
        val tiffBytes = tiff(original = date)
        val exifBody = concat("Exif".toByteArray(Charsets.US_ASCII), byteArrayOf(0, 0), tiffBytes)
        val parts = mutableListOf(
            byteArrayOf(0xFF.toByte(), 0xD8.toByte()),
            byteArrayOf(0xFF.toByte(), 0xE1.toByte()),
            be16(exifBody.size + 2),
            exifBody,
        )
        if (orientation != 1) {
            val orientationTiff = tiffWithOrientation(orientation)
            val body = concat("Exif".toByteArray(Charsets.US_ASCII), byteArrayOf(0, 0), orientationTiff)
            parts.add(byteArrayOf(0xFF.toByte(), 0xE1.toByte()))
            parts.add(be16(body.size + 2))
            parts.add(body)
        }
        parts.add(sof(width, height))
        parts.add(byteArrayOf(0xFF.toByte(), 0xD9.toByte()))
        return concat(*parts.toTypedArray())
    }

    fun jpegWithExifTiff(tiff: ByteArray, withImage: Boolean = false): ByteArray {
        val exifBody = concat("Exif".toByteArray(Charsets.US_ASCII), byteArrayOf(0, 0), tiff)
        val parts = mutableListOf(
            byteArrayOf(0xFF.toByte(), 0xD8.toByte()),
            byteArrayOf(0xFF.toByte(), 0xE1.toByte()),
            be16(exifBody.size + 2),
            exifBody,
        )
        if (withImage) {
            parts.add(byteArrayOf(0xFF.toByte(), 0xE0.toByte(), 0x00, 0x10))
            parts.add("JFIF".toByteArray(Charsets.US_ASCII))
            parts.add(ByteArray(11))
            parts.add(sof(16, 16))
        }
        parts.add(byteArrayOf(0xFF.toByte(), 0xD9.toByte()))
        return concat(*parts.toTypedArray())
    }

    private fun sof(width: Int, height: Int): ByteArray = byteArrayOf(
        0xFF.toByte(), 0xC0.toByte(), 0x00, 0x11, 0x08,
        ((height ushr 8) and 0xFF).toByte(), (height and 0xFF).toByte(),
        ((width ushr 8) and 0xFF).toByte(), (width and 0xFF).toByte(),
        0x03, 0x01, 0x11, 0x00, 0x02, 0x11, 0x01, 0x03, 0x11, 0x01,
    )

    fun tiffWithOrientation(orientation: Int): ByteArray {
        val out = ByteArray(26)
        out[0] = 0x49
        out[1] = 0x49
        out[2] = 0x2A
        out[4] = 8
        out[8] = 1
        out[10] = 0x12
        out[11] = 0x01
        out[12] = 0x03
        out[14] = 1
        out[18] = (orientation and 0xFF).toByte()
        return out
    }

    /** Minimal JPEG with SOF dimensions and optional EXIF orientation. */
    fun jpegWithDimensions(width: Int, height: Int, orientation: Int = 1): ByteArray {
        val out = ByteArrayOutputStream()
        out.write(byteArrayOf(0xFF.toByte(), 0xD8.toByte()))
        if (orientation != 1) {
            val tiff = tiffWithOrientation(orientation)
            val exifBody = concat("Exif".toByteArray(Charsets.US_ASCII), byteArrayOf(0, 0), tiff)
            out.write(byteArrayOf(0xFF.toByte(), 0xE1.toByte()))
            out.write(be16(exifBody.size + 2))
            out.write(exifBody)
        }
        out.write(sof(width, height))
        out.write(byteArrayOf(0xFF.toByte(), 0xD9.toByte()))
        return out.toByteArray()
    }

    /** JPEG with an IFD1 embedded thumbnail in its EXIF block. */
    fun jpegWithEmbeddedThumb(
        orientation: Int = 1,
        thumbWidth: Int = 160,
        thumbHeight: Int = 120,
        thumbPadding: Int = 120,
    ): ByteArray {
        val thumb = concat(
            byteArrayOf(0xFF.toByte(), 0xD8.toByte()),
            sof(thumbWidth, thumbHeight),
            ByteArray(thumbPadding),
            byteArrayOf(0xFF.toByte(), 0xD9.toByte()),
        )
        val ifd1 = 26
        val thumbOffset = 56
        val out = ByteArray(thumbOffset)
        // TIFF header
        out[0] = 0x49
        out[1] = 0x49
        out[2] = 0x2A
        out[4] = 8
        // IFD0 at 8: one orientation entry, next IFD at 26
        out[8] = 1
        out[10] = 0x12
        out[11] = 0x01
        out[12] = 0x03
        out[14] = 1
        out[18] = (orientation and 0xFF).toByte()
        out[22] = ifd1.toByte()
        // IFD1 at 26: thumbnail offset and length
        out[26] = 2
        out[28] = 0x01
        out[29] = 0x02
        out[30] = 4
        out[32] = 1
        out[36] = thumbOffset.toByte()
        out[40] = 0x02
        out[41] = 0x02
        out[42] = 4
        out[44] = 1
        out[48] = (thumb.size and 0xFF).toByte()
        out[49] = ((thumb.size ushr 8) and 0xFF).toByte()
        out[50] = ((thumb.size ushr 16) and 0xFF).toByte()
        out[51] = ((thumb.size ushr 24) and 0xFF).toByte()
        val tiff = concat(out, thumb)
        return jpegWithExifTiff(tiff)
    }

    /** Minimal HEIC container with a meta/iinf/iloc Exif item. */
    fun heicWithExifDate(date: String): ByteArray {
        val dateBytes = ByteArray(20)
        date.toByteArray(Charsets.US_ASCII).copyInto(dateBytes)
        val tiffBytes = concat(
            byteArrayOf(0x49, 0x49, 0x2A, 0x00, 8, 0, 0, 0),
            byteArrayOf(1, 0), // IFD0 count
            byteArrayOf(0x69, 0x87.toByte()), // 0x8769
            byteArrayOf(4, 0),
            byteArrayOf(1, 0, 0, 0),
            byteArrayOf(26, 0, 0, 0),
            byteArrayOf(0, 0, 0, 0),
            byteArrayOf(1, 0), // Exif IFD count
            byteArrayOf(0x03, 0x90.toByte()), // 0x9003
            byteArrayOf(2, 0),
            byteArrayOf(20, 0, 0, 0),
            byteArrayOf(44, 0, 0, 0),
            byteArrayOf(0, 0, 0, 0),
            dateBytes,
        )
        val exifItem = concat(byteArrayOf(0, 0, 0, 6), tiffBytes)
        val ftyp = box(
            "ftyp",
            "heic".toByteArray(Charsets.US_ASCII),
            ByteArray(4),
            "mif1".toByteArray(Charsets.US_ASCII),
        )
        val infe = box(
            "infe",
            byteArrayOf(2, 0, 0, 0, 0, 1, 0, 0),
            "Exif".toByteArray(Charsets.US_ASCII),
            byteArrayOf(0),
        )
        val iinf = box(
            "iinf",
            byteArrayOf(0, 0, 0, 0, 0, 1),
            infe,
        )
        val exifItemOffset = ftyp.size + 81
        val ilocBody = concat(
            byteArrayOf(0, 0, 0, 0),
            byteArrayOf(0x44, 0x40),
            byteArrayOf(0, 1),
            byteArrayOf(0, 1),
            byteArrayOf(0, 0),
            be32(exifItemOffset),
            byteArrayOf(0, 1),
            be32(0),
            be32(exifItem.size),
        )
        val iloc = box("iloc", ilocBody)
        val meta = box("meta", byteArrayOf(0, 0, 0, 0), iinf, iloc)
        check(ftyp.size + meta.size == exifItemOffset) { "HEIC layout changed" }
        return concat(ftyp, meta, exifItem)
    }

    /** Minimal MP4 with an mvhd creation time (seconds since 1904 UTC). */
    fun mp4WithMvhd(
        seconds: Long,
        version: Int = 0,
        headPad: Int = 0,
        tailPad: Int = 0,
    ): ByteArray {
        val creation: ByteArray
        if (version == 1) {
            val four = ByteArray(4) { i -> ((seconds ushr (24 - 8 * i)) and 0xFF).toByte() }
            creation = concat(ByteArray(4), four)
        } else {
            creation = ByteArray(4) { i -> ((seconds ushr (24 - 8 * i)) and 0xFF).toByte() }
        }
        val mvhd = box(
            "mvhd",
            byteArrayOf(version.toByte(), 0, 0, 0),
            creation,
            ByteArray(80),
        )
        val moov = box("moov", mvhd)
        val ftyp = box("ftyp", "isom".toByteArray(Charsets.US_ASCII), ByteArray(4))
        return concat(ftyp, ByteArray(headPad), moov, ByteArray(tailPad))
    }
}
