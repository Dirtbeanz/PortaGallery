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

    /** TIFF block with optional IFD0 orientation, DateTime (0x0132) and Exif IFD dates. */
    fun tiff(
        little: Boolean = true,
        modification: String? = null,
        original: String? = null,
        digitized: String? = null,
        orientation: Int = 1,
    ): ByteArray {
        val exifEntries = listOfNotNull(
            original?.let { 0x9003 to it },
            digitized?.let { 0x9004 to it },
        )
        val ifd0Count = (if (orientation != 1) 1 else 0) +
            (if (modification != null) 1 else 0) +
            (if (exifEntries.isNotEmpty()) 1 else 0)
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
        if (orientation != 1) {
            put16(e, 0x0112)
            put16(e + 2, 3)
            put32(e + 4, 1)
            put16(e + 8, orientation)
            put16(e + 10, 0)
            e += 12
        }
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

    /** JPEG with camera EXIF tags, pixel dimensions and GPS data. */
    fun jpegWithMetadata(
        make: String = "TestCam",
        model: String = "Model X",
        dateOriginal: String? = "2024:03:04 10:00:00",
        iso: Int = 400,
        fNumberNum: Int = 28,
        fNumberDen: Int = 10,
        exposureNum: Int = 1,
        exposureDen: Int = 250,
        focalNum: Int = 50,
        focalDen: Int = 1,
        pixelWidth: Int = 600,
        pixelHeight: Int = 400,
        lat: Double? = 48.8566,
        lon: Double? = 2.3522,
        latRef: String = "N",
        lonRef: String = "E",
    ): ByteArray {
        val tiffBytes = tiffWithMetadata(
            make, model, dateOriginal, iso, fNumberNum, fNumberDen, exposureNum, exposureDen,
            focalNum, focalDen, pixelWidth, pixelHeight, lat, lon, latRef, lonRef,
        )
        val exifBody = concat("Exif".toByteArray(Charsets.US_ASCII), byteArrayOf(0, 0), tiffBytes)
        return concat(
            byteArrayOf(0xFF.toByte(), 0xD8.toByte()),
            byteArrayOf(0xFF.toByte(), 0xE1.toByte()),
            be16(exifBody.size + 2),
            exifBody,
            sof(600, 400),
            byteArrayOf(0xFF.toByte(), 0xD9.toByte()),
        )
    }

    @Suppress("LongParameterList")
    private fun tiffWithMetadata(
        make: String,
        model: String,
        dateOriginal: String?,
        iso: Int,
        fNumberNum: Int,
        fNumberDen: Int,
        exposureNum: Int,
        exposureDen: Int,
        focalNum: Int,
        focalDen: Int,
        pixelWidth: Int,
        pixelHeight: Int,
        lat: Double?,
        lon: Double?,
        latRef: String,
        lonRef: String,
    ): ByteArray {
        val makeB = (make + "\u0000").toByteArray(Charsets.US_ASCII)
        val modelB = (model + "\u0000").toByteArray(Charsets.US_ASCII)
        val dateB = dateOriginal?.let { (it + "\u0000").toByteArray(Charsets.US_ASCII) }
        val hasGps = lat != null && lon != null
        val ifd0Count = 3 + (if (hasGps) 1 else 0)
        val exifCount = 5 + (if (dateB != null) 1 else 0)
        val gpsCount = if (hasGps) 4 else 0
        val ifd0Offset = 8
        val ifd0Size = 2 + 12 * ifd0Count + 4
        val exifOffset = ifd0Offset + ifd0Size
        val exifSize = 2 + 12 * exifCount + 4
        val gpsOffset = exifOffset + exifSize
        val gpsSize = if (hasGps) 2 + 12 * gpsCount + 4 else 0
        var next = gpsOffset + gpsSize
        fun alloc(size: Int): Int {
            val o = next
            next += size
            return o
        }
        val makeOff = if (makeB.size > 4) alloc(makeB.size) else -1
        val modelOff = if (modelB.size > 4) alloc(modelB.size) else -1
        val dateOff = if (dateB != null) alloc(dateB.size) else -1
        val fNumOff = alloc(8)
        val expOff = alloc(8)
        val focalOff = alloc(8)
        val latOff = if (hasGps) alloc(24) else -1
        val lonOff = if (hasGps) alloc(24) else -1
        val out = ByteArray(next)
        fun put16(pos: Int, v: Int) {
            out[pos] = (v and 0xFF).toByte()
            out[pos + 1] = ((v ushr 8) and 0xFF).toByte()
        }
        fun put32(pos: Int, v: Int) {
            out[pos] = (v and 0xFF).toByte()
            out[pos + 1] = ((v ushr 8) and 0xFF).toByte()
            out[pos + 2] = ((v ushr 16) and 0xFF).toByte()
            out[pos + 3] = ((v ushr 24) and 0xFF).toByte()
        }
        fun putAscii(entryPos: Int, tag: Int, bytes: ByteArray, dataOff: Int) {
            put16(entryPos, tag)
            put16(entryPos + 2, 2)
            put32(entryPos + 4, bytes.size)
            if (bytes.size <= 4) {
                bytes.copyInto(out, entryPos + 8)
            } else {
                put32(entryPos + 8, dataOff)
                bytes.copyInto(out, dataOff)
            }
        }
        fun putRational(entryPos: Int, tag: Int, n: Int, d: Int, off: Int) {
            put16(entryPos, tag)
            put16(entryPos + 2, 5)
            put32(entryPos + 4, 1)
            put32(entryPos + 8, off)
            put32(off, n)
            put32(off + 4, d)
        }
        fun putLong(entryPos: Int, tag: Int, v: Int) {
            put16(entryPos, tag)
            put16(entryPos + 2, 4)
            put32(entryPos + 4, 1)
            put32(entryPos + 8, v)
        }
        fun putDms(entryPos: Int, tag: Int, value: Double, off: Int) {
            val abs = kotlin.math.abs(value)
            val deg = abs.toInt()
            val minFull = (abs - deg) * 60
            val min = minFull.toInt()
            val sec = (minFull - min) * 60
            put16(entryPos, tag)
            put16(entryPos + 2, 5)
            put32(entryPos + 4, 3)
            put32(entryPos + 8, off)
            put32(off, deg)
            put32(off + 4, 1)
            put32(off + 8, min)
            put32(off + 12, 1)
            put32(off + 16, Math.round(sec * 10000.0).toInt())
            put32(off + 20, 10000)
        }
        // TIFF header (little-endian)
        out[0] = 0x49
        out[1] = 0x49
        put16(2, 0x002A)
        put32(4, ifd0Offset)
        // IFD0: Make, Model, Exif IFD, GPS IFD
        put16(ifd0Offset, ifd0Count)
        var e = ifd0Offset + 2
        putAscii(e, 0x010F, makeB, makeOff)
        e += 12
        putAscii(e, 0x0110, modelB, modelOff)
        e += 12
        putLong(e, 0x8769, exifOffset)
        e += 12
        if (hasGps) {
            putLong(e, 0x8825, gpsOffset)
            e += 12
        }
        put32(e, 0)
        // Exif IFD
        put16(exifOffset, exifCount)
        var x = exifOffset + 2
        if (dateB != null) {
            putAscii(x, 0x9003, dateB, dateOff)
            x += 12
        }
        put16(x, 0x8827)
        put16(x + 2, 3)
        put32(x + 4, 1)
        put16(x + 8, iso)
        x += 12
        putRational(x, 0x829D, fNumberNum, fNumberDen, fNumOff)
        x += 12
        putRational(x, 0x829A, exposureNum, exposureDen, expOff)
        x += 12
        putRational(x, 0x920A, focalNum, focalDen, focalOff)
        x += 12
        putLong(x, 0xA002, pixelWidth)
        x += 12
        putLong(x, 0xA003, pixelHeight)
        x += 12
        put32(x, 0)
        // GPS IFD
        if (hasGps) {
            put16(gpsOffset, gpsCount)
            var g = gpsOffset + 2
            putAscii(g, 0x0001, (latRef + "\u0000").toByteArray(Charsets.US_ASCII), -1)
            g += 12
            putDms(g, 0x0002, lat!!, latOff)
            g += 12
            putAscii(g, 0x0003, (lonRef + "\u0000").toByteArray(Charsets.US_ASCII), -1)
            g += 12
            putDms(g, 0x0004, lon!!, lonOff)
            g += 12
            put32(g, 0)
        }
        return out
    }

    data class HeicSizeSpec(
        val width: Int = 0,
        val height: Int = 0,
        val orientation: Int = 1,
        val irot: Int = -1,
        val decoyWidth: Int = 0,
        val decoyHeight: Int = 0,
        val extraPad: Int = 0,
        val date: String? = null,
    )

    /** Minimal HEIC container with meta/iprp/ispe, pitm/ipma, and an Exif item. */
    fun heicWithSize(s: HeicSizeSpec): ByteArray {
        val hasExifItem = s.date != null || s.orientation != 1
        val hasSize = s.width > 0 && s.height > 0
        val exifId = 1
        val imageId = if (hasExifItem) 2 else 1

        val exifItem = ByteArrayOutputStream()
        if (hasExifItem) {
            exifItem.write(be32(6))
            exifItem.write(tiff(original = s.date, orientation = s.orientation))
        }

        val ftyp = box(
            "ftyp",
            "heic".toByteArray(Charsets.US_ASCII),
            ByteArray(4),
            "mif1".toByteArray(Charsets.US_ASCII),
        )

        var pitm = ByteArray(0)
        var iprp = ByteArray(0)
        if (hasSize) {
            pitm = box("pitm", ByteArray(4), be16(imageId))
            val ipco = ByteArrayOutputStream()
            var nextIndex = 1
            if (s.decoyWidth > 0 && s.decoyHeight > 0) {
                ipco.write(box("ispe", ByteArray(4), be32(s.decoyWidth), be32(s.decoyHeight)))
                nextIndex++
            }
            val irotIndex = if (s.irot >= 0) nextIndex++ else 0
            if (s.irot >= 0) ipco.write(box("irot", byteArrayOf((s.irot and 3).toByte())))
            val ispeIndex = nextIndex
            ipco.write(box("ispe", ByteArray(4), be32(s.width), be32(s.height)))

            val ipma = ByteArrayOutputStream()
            ipma.write(byteArrayOf(0, 0, 0, 0))
            ipma.write(be32(1))
            ipma.write(be16(imageId))
            ipma.write(byteArrayOf((if (irotIndex > 0) 2 else 1).toByte()))
            if (irotIndex > 0) ipma.write(byteArrayOf(irotIndex.toByte()))
            ipma.write(byteArrayOf(ispeIndex.toByte()))
            iprp = box(
                "iprp",
                box("ipco", ipco.toByteArray()),
                box("ipma", ipma.toByteArray()),
            )
        }

        fun infe(id: Int, type: String): ByteArray = box(
            "infe",
            byteArrayOf(2, 0, 0, 0),
            be16(id),
            be16(0),
            type.toByteArray(Charsets.US_ASCII),
            byteArrayOf(0),
        )

        val iinfBody = ByteArrayOutputStream()
        iinfBody.write(byteArrayOf(0, 0, 0, 0))
        iinfBody.write(be16((if (hasSize) 1 else 0) + (if (hasExifItem) 1 else 0)))
        if (hasSize) iinfBody.write(infe(imageId, "hvc1"))
        if (hasExifItem) iinfBody.write(infe(exifId, "Exif"))
        val iinf = box("iinf", iinfBody.toByteArray())

        val pad = if (s.extraPad > 0) box("free", ByteArray(s.extraPad)) else ByteArray(0)
        val ilocSize = 8 + 4 + 2 + 2 + (if (hasExifItem) 18 else 0)
        val metaSize = 8 + 4 + pitm.size + iinf.size + ilocSize + iprp.size
        val exifItemOffset = ftyp.size + metaSize + pad.size

        val ilocBody = ByteArrayOutputStream()
        ilocBody.write(byteArrayOf(0, 0, 0, 0, 0x44, 0x40))
        ilocBody.write(be16(if (hasExifItem) 1 else 0))
        if (hasExifItem) {
            ilocBody.write(be16(exifId))
            ilocBody.write(be16(0))
            ilocBody.write(be32(exifItemOffset))
            ilocBody.write(be16(1))
            ilocBody.write(be32(0))
            ilocBody.write(be32(exifItem.size()))
        }
        val iloc = box("iloc", ilocBody.toByteArray())
        val meta = box("meta", ByteArray(4), pitm, iinf, iloc, iprp)
        check(ftyp.size + meta.size + pad.size == exifItemOffset) { "HEIC layout changed" }
        return concat(ftyp, meta, pad, exifItem.toByteArray())
    }

    /** Minimal HEIC container with a meta/iinf/iloc Exif item. */
    fun heicWithExifDate(date: String, extraPad: Int = 0): ByteArray =
        heicWithSize(HeicSizeSpec(date = date, extraPad = extraPad))

    data class RawTiffSpec(
        val width: Int = 0,
        val height: Int = 0,
        val orientation: Int = 1,
        val subWidth: Int = 0,
        val subHeight: Int = 0,
        val exifWidth: Int = 0,
        val exifHeight: Int = 0,
        val bigEndian: Boolean = false,
        val orfMagic: Boolean = false,
    )

    /** Minimal TIFF-based RAW header with optional SubIFD and Exif dimension tags. */
    fun rawTiffWithDimensions(s: RawTiffSpec): ByteArray {
        val hasMain = s.width > 0 && s.height > 0
        val hasSub = s.subWidth > 0 && s.subHeight > 0
        val hasExif = s.exifWidth > 0 && s.exifHeight > 0
        var n0 = 0
        if (hasMain) n0 += 2
        if (s.orientation != 1) n0++
        if (hasSub) n0++
        if (hasExif) n0++
        val ifd0 = 8
        val ifd0End = ifd0 + 2 + 12 * n0 + 4
        val subIfd = ifd0End
        val subEnd = if (hasSub) subIfd + 2 + 12 * 2 + 4 else subIfd
        val exifIfd = subEnd
        val exifEnd = if (hasExif) exifIfd + 2 + 12 * 2 + 4 else exifIfd
        val be = s.bigEndian
        val out = ByteArrayOutputStream()
        fun put16e(v: Int) {
            if (be) {
                out.write(be16(v))
            } else {
                out.write(v and 0xFF)
                out.write((v ushr 8) and 0xFF)
            }
        }
        fun put32e(v: Int) {
            if (be) {
                out.write(be32(v))
            } else {
                out.write(v and 0xFF)
                out.write((v ushr 8) and 0xFF)
                out.write((v ushr 16) and 0xFF)
                out.write((v ushr 24) and 0xFF)
            }
        }
        fun entry(tag: Int, type: Int, count: Int, value: Int) {
            put16e(tag)
            put16e(type)
            put32e(count)
            put32e(value)
        }
        fun shortEntry(tag: Int, value: Int) {
            put16e(tag)
            put16e(3)
            put32e(1)
            put16e(value)
            put16e(0)
        }
        out.write((if (be) "MM" else "II").toByteArray(Charsets.US_ASCII))
        put16e(if (s.orfMagic) 0x4F52 else 0x002A)
        put32e(8)
        put16e(n0)
        if (hasMain) {
            entry(0x0100, 4, 1, s.width)
            entry(0x0101, 4, 1, s.height)
        }
        if (s.orientation != 1) shortEntry(0x0112, s.orientation)
        if (hasSub) entry(0x014A, 4, 1, subIfd)
        if (hasExif) entry(0x8769, 4, 1, exifIfd)
        put32e(0)
        check(out.size() == ifd0End) { "TIFF IFD0 layout changed" }
        if (hasSub) {
            put16e(2)
            entry(0x0100, 4, 1, s.subWidth)
            entry(0x0101, 4, 1, s.subHeight)
            put32e(0)
        }
        if (hasExif) {
            put16e(2)
            entry(0xA002, 4, 1, s.exifWidth)
            entry(0xA003, 4, 1, s.exifHeight)
            put32e(0)
        }
        check(out.size() == exifEnd) { "TIFF Exif layout changed" }
        return out.toByteArray()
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
