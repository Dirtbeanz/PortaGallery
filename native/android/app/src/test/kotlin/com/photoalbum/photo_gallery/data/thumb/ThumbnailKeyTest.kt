package com.photoalbum.photo_gallery.data.thumb

import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Test

class ThumbnailKeyTest {
    @Test
    fun matchesFlutterFnv1aVectors() {
        assertEquals(
            "ee6ce9e1",
            ThumbnailKey.key("/photos/a.jpg", 12345, 1_700_000_000_000),
        )
        assertEquals(
            "29ff97fd",
            ThumbnailKey.key(
                "/storage/emulated/0/DCIM/Camera/IMG_20240101_120000.jpg",
                2_345_678,
                1_719_835_200_000,
            ),
        )
    }

    @Test
    fun hashesUtf16CodeUnits() {
        assertEquals(
            "80b441aa",
            ThumbnailKey.key("/photos/caf\u00e9.png", 99, 0),
        )
    }

    @Test
    fun usesLowercaseHexWithoutPadding() {
        val key = ThumbnailKey.key("/x.jpg", 1, 2)
        assertEquals(key.lowercase(), key)
        assertEquals(false, key.startsWith("0x"))
    }

    @Test
    fun targetFileIsKeyPlusJpg() {
        val dir = File("/tmp/thumbs")
        assertEquals(
            File(dir, "ee6ce9e1.jpg"),
            ThumbnailKey.target(dir, "/photos/a.jpg", 12345, 1_700_000_000_000),
        )
    }
}
