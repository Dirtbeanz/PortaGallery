package com.photoalbum.photo_gallery.data.cache

import com.photoalbum.photo_gallery.data.metadata.GeoPoint
import com.photoalbum.photo_gallery.data.metadata.GpsReader
import java.io.File
import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class NativeCacheTest {
    @Test
    fun storesReplacesAndReloadsRowsByKind() {
        val dir = Files.createTempDirectory("native-cache-test").toFile()
        try {
            val file = File(dir, "native_cache.db")
            val cache = NativeCache(file)
            assertTrue(
                cache.putMany(
                    "gps",
                    listOf(
                        "/a.jpg" to NativeCacheEntry(10, 20, "48.8,2.3"),
                        "/b.jpg" to NativeCacheEntry(11, 21, ""),
                    ),
                ),
            )
            assertTrue(
                cache.putMany(
                    "signature",
                    listOf("/a.jpg" to NativeCacheEntry(10, 20, "sig")),
                ),
            )
            assertTrue(
                cache.putMany(
                    "gps",
                    listOf("/a.jpg" to NativeCacheEntry(12, 22, "51.5,-0.1")),
                ),
            )
            cache.close()

            val reopened = NativeCache(file)
            val gps = reopened.load("gps")
            assertEquals(2, gps.size)
            assertEquals(NativeCacheEntry(12, 22, "51.5,-0.1"), gps["/a.jpg"])
            assertEquals("", gps["/b.jpg"]!!.value)
            assertEquals("sig", reopened.load("signature")["/a.jpg"]!!.value)
            assertTrue(reopened.load("missing").isEmpty())
            reopened.close()
            // Closed caches never reopen and write a new SQLite handle.
            assertTrue(reopened.load("gps").isEmpty())
            assertFalse(reopened.putMany("gps", listOf("/c.jpg" to NativeCacheEntry(1, 2, ""))))
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test
    fun gpsCodecRoundTripsAndRejectsBadValues() {
        assertEquals("", GpsReader.encode(null))
        assertEquals("48.8566,2.3522", GpsReader.encode(GeoPoint(48.8566, 2.3522)))
        assertEquals(GeoPoint(48.8566, 2.3522), GpsReader.decode("48.8566,2.3522"))
        assertEquals(GeoPoint(-33.8688, 151.2093), GpsReader.decode("-33.8688,151.2093"))
        assertNull(GpsReader.decode(""))
        assertNull(GpsReader.decode("abc"))
        assertNull(GpsReader.decode("1,2,3"))
        assertNull(GpsReader.decode("95,0"))
        assertNull(GpsReader.decode("0,0"))
        assertNull(GpsReader.decode("NaN,0"))
        assertNull(GpsReader.decode("48.8,Infinity"))
    }
}
