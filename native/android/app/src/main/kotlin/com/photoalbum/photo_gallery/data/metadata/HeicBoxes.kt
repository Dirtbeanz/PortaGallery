package com.photoalbum.photo_gallery.data.metadata

/** ISO BMFF box scanning helpers for HEIC/HEIF metadata. */
internal object HeicBoxes {
    class Box(val type: String, val start: Int, val end: Int)

    fun next(b: ByteArray, off: Int, limit: Int): Box? {
        val bound = minOf(limit, b.size)
        if (off < 0 || off + 8 > bound) return null
        var size = u32be(b, off)
        val type = String(b, off + 4, 4, Charsets.US_ASCII)
        var contentStart = off + 8
        if (size == 1L) {
            if (off + 16 > bound) return null
            val hi = u32be(b, off + 8)
            val lo = u32be(b, off + 12)
            size = (hi shl 32) or lo
            contentStart = off + 16
        } else if (size == 0L) {
            size = (bound - off).toLong()
        }
        if (size < 8 || off + size > bound.toLong()) return null
        return Box(type, contentStart, (off + size).toInt())
    }

    fun find(b: ByteArray, start: Int, end: Int, type: String): Box? {
        var off = start
        while (off < end) {
            val box = next(b, off, end) ?: return null
            if (box.type == type) return box
            off = box.end
        }
        return null
    }

    fun exifItemId(b: ByteArray, iinfStart: Int, iinfEnd: Int): Int? {
        try {
            if (iinfStart + 4 > iinfEnd) return null
            val version = b[iinfStart].toInt() and 0xFF
            var p = iinfStart + 4
            val count: Int
            if (version == 0) {
                if (p + 2 > iinfEnd) return null
                count = u16(b, p, little = false)
                p += 2
            } else {
                if (p + 4 > iinfEnd) return null
                count = u32be(b, p).toInt()
                p += 4
            }
            var i = 0
            while (i < count && p < iinfEnd) {
                val box = next(b, p, iinfEnd) ?: return null
                if (box.type == "infe" && box.start + 12 <= box.end) {
                    val infeVersion = b[box.start].toInt() and 0xFF
                    if (infeVersion >= 2) {
                        val itemId = u16(b, box.start + 4, little = false)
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

    fun itemExtent(b: ByteArray, ilocStart: Int, ilocEnd: Int, itemId: Int): Pair<Long, Long>? {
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
                itemCount = u16(b, p, little = false)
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
                    id = u16(b, p, little = false)
                    p += 2
                } else {
                    if (p + 4 > ilocEnd) return null
                    id = u32be(b, p).toInt()
                    p += 4
                }
                if (version >= 1) {
                    if (p + 2 > ilocEnd) return null
                    p += 2
                }
                if (p + 2 > ilocEnd) return null
                p += 2
                val baseOffset = readSized(b, p, baseOffsetSize, ilocEnd)
                p += baseOffsetSize
                if (baseOffset == null || p + 2 > ilocEnd) return null
                val extentCount = u16(b, p, little = false)
                p += 2
                var e = 0
                while (e < extentCount && p < ilocEnd) {
                    if (version >= 1 && indexSize > 0) {
                        if (p + indexSize > ilocEnd) return null
                        p += indexSize
                    }
                    val extentOffset = readSized(b, p, offsetSize, ilocEnd)
                    p += offsetSize
                    val extentLength = readSized(b, p, lengthSize, ilocEnd)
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

    private fun readSized(b: ByteArray, p: Int, size: Int, limit: Int): Long? {
        if (size == 0) return 0L
        if (size < 0 || size > 8 || p < 0 || p + size > limit) return null
        var value = 0L
        for (i in 0 until size) {
            value = (value shl 8) or (b[p + i].toLong() and 0xFF)
            if (value < 0) return null
        }
        return value
    }
}
