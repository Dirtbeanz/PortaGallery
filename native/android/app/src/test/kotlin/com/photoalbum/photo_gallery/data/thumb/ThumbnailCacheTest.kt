package com.photoalbum.photo_gallery.data.thumb

import com.photoalbum.photo_gallery.TestFixtures
import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File
import java.nio.file.Files
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicInteger
import org.junit.After
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

class ThumbnailCacheTest {
    private lateinit var root: File
    private lateinit var cacheDir: File

    private class FakeGenerator(
        @Volatile var decoded: ByteArray? = TestFixtures.jpegWithDimensions(320, 240),
        @Volatile var rotated: ByteArray? = TestFixtures.jpegWithDimensions(240, 320),
        @Volatile var onDecode: (() -> Unit)? = null,
    ) : ThumbnailGenerator {
        val decodeCalls = mutableListOf<PhotoItem>()
        val rotateCalls = mutableListOf<Pair<Int, Int>>()

        override fun decodeThumbnail(item: PhotoItem): ByteArray? {
            synchronized(this) { decodeCalls.add(item) }
            onDecode?.invoke()
            return decoded
        }

        override fun rotateJpeg(jpeg: ByteArray, orientation: Int): ByteArray? {
            synchronized(this) { rotateCalls.add(jpeg.size to orientation) }
            return rotated
        }
    }

    @Before
    fun setUp() {
        root = Files.createTempDirectory("thumb-cache-test").toFile()
        cacheDir = File(root, "thumbnails")
    }

    @After
    fun tearDown() {
        root.deleteRecursively()
    }

    private fun item(
        name: String = "photo.jpg",
        sizeBytes: Long = 1234,
        modifiedAtMs: Long = 1_700_000_000_000L,
        isVideo: Boolean = false,
    ): PhotoItem {
        val file = File(root, name)
        if (!file.exists()) file.writeBytes(byteArrayOf(1, 2, 3))
        return PhotoItem(
            path = file.path,
            name = name,
            album = "",
            sizeBytes = sizeBytes,
            modifiedAtMs = modifiedAtMs,
            isVideo = isVideo,
        )
    }

    @Test
    fun generatesAndReusesCachedFile() {
        val generator = FakeGenerator()
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item()

        val target = cache.get(photo)

        assertNotNull(target)
        assertTrue(target!!.isFile)
        assertEquals(cacheDir, target.parentFile)
        assertEquals("${ThumbnailKey.key(photo.path, photo.sizeBytes, photo.modifiedAtMs)}.jpg", target.name)
        assertArrayEquals(generator.decoded, target.readBytes())
        assertEquals(1, generator.decodeCalls.size)

        val again = cache.get(photo)
        assertEquals(target, again)
        assertEquals(1, generator.decodeCalls.size)
        assertEquals(listOf(target.name), cacheDir.list()!!.toList())
    }

    @Test
    fun acceptsCachedThumbnailWithinRatioTolerance() {
        val generator = FakeGenerator()
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item()
        val target = cache.targetFor(photo)
        cacheDir.mkdirs()
        target.writeBytes(TestFixtures.jpegWithDimensions(320, 240))

        // 320/240 = 1.3333; 1.35 is within 5%.
        val result = cache.get(photo, trustedRatio = 1.35)

        assertEquals(target, result)
        assertTrue(generator.decodeCalls.isEmpty())
    }

    @Test
    fun regeneratesThumbnailWhenRatioDiffers() {
        val generator = FakeGenerator(decoded = TestFixtures.jpegWithDimensions(320, 180))
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item()
        val target = cache.targetFor(photo)
        cacheDir.mkdirs()
        target.writeBytes(TestFixtures.jpegWithDimensions(320, 240))

        val result = cache.get(photo, trustedRatio = 16.0 / 9.0)

        assertEquals(target, result)
        assertEquals(1, generator.decodeCalls.size)
        assertArrayEquals(generator.decoded, target.readBytes())

        // The new file matches the trusted ratio, so it is reused.
        val again = cache.get(photo, trustedRatio = 16.0 / 9.0)
        assertEquals(target, again)
        assertEquals(1, generator.decodeCalls.size)
    }

    @Test
    fun regeneratesCachedFileWithUnreadableDimensions() {
        val generator = FakeGenerator()
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item()
        val target = cache.targetFor(photo)
        cacheDir.mkdirs()
        target.writeBytes(byteArrayOf(1, 2, 3, 4))

        val result = cache.get(photo, trustedRatio = 1.3333)

        assertEquals(target, result)
        assertEquals(1, generator.decodeCalls.size)
    }

    @Test
    fun cachedThumbnailWithWrongRatioIsRegeneratedWhenTrustedRatioIsUnknown() {
        val source = File(root, "original.jpg")
        source.writeBytes(TestFixtures.jpegWithDimensions(300, 200))
        val generator = FakeGenerator(decoded = TestFixtures.jpegWithDimensions(320, 213))
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item(name = "original.jpg")
        val target = cache.targetFor(photo)
        cacheDir.mkdirs()
        target.writeBytes(TestFixtures.jpegWithDimensions(320, 240)) // 1.333 vs 1.5

        val result = cache.get(photo)

        assertEquals(target, result)
        assertEquals(1, generator.decodeCalls.size)
        assertArrayEquals(generator.decoded, target.readBytes())
    }

    @Test
    fun cachedThumbnailMatchingOriginalRatioIsKept() {
        val source = File(root, "original.jpg")
        source.writeBytes(TestFixtures.jpegWithDimensions(300, 200))
        val generator = FakeGenerator()
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item(name = "original.jpg")
        val target = cache.targetFor(photo)
        cacheDir.mkdirs()
        target.writeBytes(TestFixtures.jpegWithDimensions(320, 213)) // 1.502 vs 1.5

        assertEquals(target, cache.get(photo))
        assertTrue(generator.decodeCalls.isEmpty())
    }

    @Test
    fun cachedThumbnailForRotatedOriginalIsRegenerated() {
        val source = File(root, "rotated.jpg")
        // Orientation 3 keeps 300x200 dims, so only the orientation check catches it.
        source.writeBytes(TestFixtures.jpegWithDimensions(300, 200, orientation = 3))
        val generator = FakeGenerator(decoded = TestFixtures.jpegWithDimensions(320, 213))
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item(name = "rotated.jpg")
        val target = cache.targetFor(photo)
        cacheDir.mkdirs()
        target.writeBytes(TestFixtures.jpegWithDimensions(320, 213))

        assertEquals(target, cache.get(photo))
        assertEquals(1, generator.decodeCalls.size)
    }

    @Test
    fun orientation6OriginalIsCheckedByDisplayDimensions() {
        val source = File(root, "turned.jpg")
        source.writeBytes(TestFixtures.jpegWithDimensions(80, 40, orientation = 6)) // display 40x80
        val generator = FakeGenerator(decoded = TestFixtures.jpegWithDimensions(240, 320))
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item(name = "turned.jpg")
        val target = cache.targetFor(photo)
        cacheDir.mkdirs()
        target.writeBytes(TestFixtures.jpegWithDimensions(320, 240)) // wrong orientation

        assertEquals(target, cache.get(photo))
        assertEquals(1, generator.decodeCalls.size)
        assertArrayEquals(generator.decoded, target.readBytes())
    }

    @Test
    fun unreadableCachedThumbnailIsRegeneratedWithoutTrustedRatio() {
        val source = File(root, "original.jpg")
        source.writeBytes(TestFixtures.jpegWithDimensions(300, 200))
        val generator = FakeGenerator()
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item(name = "original.jpg")
        val target = cache.targetFor(photo)
        cacheDir.mkdirs()
        target.writeBytes(byteArrayOf(1, 2, 3))

        assertEquals(target, cache.get(photo))
        assertEquals(1, generator.decodeCalls.size)
    }

    @Test
    fun cachedVideoThumbnailIsKeptWithoutSourceChecks() {
        val source = File(root, "clip.mp4")
        source.writeBytes(TestFixtures.jpegWithDimensions(300, 200))
        val generator = FakeGenerator()
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item(name = "clip.mp4", isVideo = true)
        val target = cache.targetFor(photo)
        cacheDir.mkdirs()
        target.writeBytes(TestFixtures.jpegWithDimensions(320, 240))

        assertEquals(target, cache.get(photo))
        assertTrue(generator.decodeCalls.isEmpty())
    }

    @Test
    fun usesEmbeddedThumbnailWithoutDecoding() {
        val source = File(root, "embedded.jpg")
        source.writeBytes(TestFixtures.jpegWithEmbeddedThumb(orientation = 1))
        val generator = FakeGenerator()
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item(name = "embedded.jpg")

        val target = cache.get(photo)

        assertNotNull(target)
        assertTrue(generator.decodeCalls.isEmpty())
        assertTrue(generator.rotateCalls.isEmpty())
        val cached = target!!.readBytes()
        assertTrue(cached.size >= 100)
        assertEquals(160, com.photoalbum.photo_gallery.data.metadata.JpegInspector.jpegDimensionsRaw(cached)!!.width)
    }

    @Test
    fun rotatesEmbeddedThumbnailForOrientation6() {
        val source = File(root, "embedded.jpg")
        source.writeBytes(TestFixtures.jpegWithEmbeddedThumb(orientation = 6))
        val generator = FakeGenerator()
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item(name = "embedded.jpg")

        val target = cache.get(photo)

        assertNotNull(target)
        assertTrue(generator.decodeCalls.isEmpty())
        assertEquals(1, generator.rotateCalls.size)
        assertEquals(6, generator.rotateCalls.single().second)
        assertArrayEquals(generator.rotated, target!!.readBytes())
    }

    @Test
    fun fallsBackToDecodeForOtherOrientations() {
        val source = File(root, "embedded.jpg")
        source.writeBytes(TestFixtures.jpegWithEmbeddedThumb(orientation = 2))
        val generator = FakeGenerator()
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item(name = "embedded.jpg")

        val target = cache.get(photo)

        assertNotNull(target)
        assertEquals(1, generator.decodeCalls.size)
        assertTrue(generator.rotateCalls.isEmpty())
    }

    @Test
    fun fallsBackToDecodeWhenEmbeddedThumbIsSmall() {
        val source = File(root, "small-thumb.jpg")
        source.writeBytes(TestFixtures.jpegWithEmbeddedThumb(thumbWidth = 64, thumbHeight = 48))
        val generator = FakeGenerator()
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item(name = "small-thumb.jpg")

        assertNotNull(cache.get(photo))
        assertEquals(1, generator.decodeCalls.size)
    }

    @Test
    fun fallsBackToDecodeWhenEmbeddedThumbIsTooLarge() {
        val source = File(root, "big-thumb.jpg")
        source.writeBytes(
            TestFixtures.jpegWithEmbeddedThumb(
                thumbWidth = 160,
                thumbHeight = 120,
                thumbPadding = 2 * 1024 * 1024,
            ),
        )
        val generator = FakeGenerator()
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item(name = "big-thumb.jpg")

        assertNotNull(cache.get(photo))
        assertEquals(1, generator.decodeCalls.size)
    }

    @Test
    fun usesEmbeddedThumbThatIsLargerThan64Kb() {
        val source = File(root, "large-thumb.jpg")
        source.writeBytes(
            TestFixtures.jpegWithEmbeddedThumb(
                thumbWidth = 160,
                thumbHeight = 120,
                thumbPadding = 70_000,
            ),
        )
        val generator = FakeGenerator()
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item(name = "large-thumb.jpg")

        val target = cache.get(photo)

        assertNotNull(target)
        assertTrue(generator.decodeCalls.isEmpty())
        assertEquals(160, com.photoalbum.photo_gallery.data.metadata.JpegInspector.jpegDimensionsRaw(target!!.readBytes())!!.width)
    }

    @Test
    fun videosSkipEmbeddedThumbnailPath() {
        val source = File(root, "clip.mp4")
        source.writeBytes(TestFixtures.jpegWithEmbeddedThumb(orientation = 1))
        val generator = FakeGenerator()
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item(name = "clip.mp4", isVideo = true)

        assertNotNull(cache.get(photo))
        assertEquals(1, generator.decodeCalls.size)
        assertTrue(generator.rotateCalls.isEmpty())
    }

    @Test
    fun generatorFailureLeavesNoFileOrTempFile() {
        val generator = FakeGenerator(decoded = null)
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item()

        assertNull(cache.get(photo))

        assertFalse(cache.targetFor(photo).exists())
        assertTrue(cacheDir.listFiles()?.isEmpty() ?: true)
    }

    @Test
    fun emptyGeneratorOutputIsTreatedAsFailure() {
        val generator = FakeGenerator(decoded = ByteArray(0))
        val cache = ThumbnailCache(cacheDir, generator)
        val photo = item()

        assertNull(cache.get(photo))
        assertFalse(cache.targetFor(photo).exists())
    }

    @Test
    fun runsAtMostThreeJobsAtOnce() {
        val active = AtomicInteger(0)
        val maxActive = AtomicInteger(0)
        val started = CountDownLatch(3)
        val release = CountDownLatch(1)
        val generator = FakeGenerator(
            onDecode = {
                val now = active.incrementAndGet()
                maxActive.updateAndGet { maxOf(it, now) }
                started.countDown()
                release.await(10, TimeUnit.SECONDS)
                active.decrementAndGet()
            },
        )
        val cache = ThumbnailCache(cacheDir, generator)
        val items = (1..6).map { item(name = "photo$it.jpg", modifiedAtMs = 1000L + it) }
        val results = arrayOfNulls<File>(items.size)
        val threads = items.mapIndexed { index, photo ->
            Thread { results[index] = cache.get(photo) }.apply { start() }
        }

        assertTrue("Three jobs should start", started.await(10, TimeUnit.SECONDS))
        Thread.sleep(150)
        assertEquals("Only three jobs may run at once", 3, active.get())
        release.countDown()
        threads.forEach { it.join(10_000) }

        assertTrue(threads.none { it.isAlive })
        assertEquals(3, maxActive.get())
        assertTrue(results.all { it != null && it.isFile })
    }
}
