package com.photoalbum.photo_gallery.ui.grid

import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File
import java.nio.file.Files
import java.util.Collections
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicInteger
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

class ThumbnailLoaderTest {
    private lateinit var dir: File

    @Before
    fun setUp() {
        dir = Files.createTempDirectory("thumb-loader-test").toFile()
    }

    @After
    fun tearDown() {
        dir.deleteRecursively()
    }

    private fun photo(name: String) = PhotoItem(
        path = "/lib/${name.removePrefix("/")}",
        name = name.substringAfterLast('/'),
        album = "",
        sizeBytes = 1,
        modifiedAtMs = 1000,
        isVideo = false,
    )

    private fun outputFile(name: String): File =
        File(dir, name.substringAfterLast('/').ifEmpty { "x" } + ".jpg")

    @Test
    fun generatesEachVisiblePhotoOnceAndReportsReady() {
        val generated = Collections.synchronizedList(mutableListOf<String>())
        val ready = Collections.synchronizedList(mutableListOf<Pair<String, File>>())
        val readyLatch = CountDownLatch(3)
        val loader = ThumbnailLoader(maxWorkers = 3) { item ->
            generated.add(item.path)
            outputFile(item.path).also { it.writeText(item.path) }
        }
        loader.onReady = { item, file ->
            ready.add(item.path to file)
            readyLatch.countDown()
        }
        try {
            val items = listOf(photo("a.jpg"), photo("b.jpg"), photo("c.jpg"))
            loader.setVisible(items)
            assertTrue(loader.awaitIdle())
            assertTrue(readyLatch.await(5, TimeUnit.SECONDS))

            assertEquals(3, ready.size)
            assertEquals(setOf("a.jpg", "b.jpg", "c.jpg").map { "/lib/$it" }.toSet(), generated.toSet())
            assertTrue(ready.all { it.second.isFile })
            assertEquals(3, generated.size)

            // Asking again for photos that are already done does not regenerate them.
            loader.setVisible(items)
            assertTrue(loader.awaitIdle())
            assertEquals(3, generated.size)
        } finally {
            loader.close()
        }
    }

    @Test
    fun processesPendingPhotosInPathOrder() {
        val generated = Collections.synchronizedList(mutableListOf<String>())
        val loader = ThumbnailLoader(maxWorkers = 1) { item ->
            generated.add(item.path)
            outputFile(item.path).also { it.writeText("x") }
        }
        try {
            loader.setVisible(listOf(photo("z.jpg"), photo("a.jpg"), photo("m.jpg")))
            assertTrue(loader.awaitIdle())
            assertEquals(listOf("/lib/a.jpg", "/lib/m.jpg", "/lib/z.jpg"), generated.toList())
        } finally {
            loader.close()
        }
    }

    @Test
    fun runsAtMostThreeWorkersAtOnce() {
        val active = AtomicInteger(0)
        val maxActive = AtomicInteger(0)
        val started = CountDownLatch(3)
        val release = CountDownLatch(1)
        val finished = AtomicInteger(0)
        val loader = ThumbnailLoader(maxWorkers = 3) { item ->
            val now = active.incrementAndGet()
            maxActive.updateAndGet { maxOf(it, now) }
            started.countDown()
            release.await(10, TimeUnit.SECONDS)
            active.decrementAndGet()
            finished.incrementAndGet()
            outputFile(item.path).also { it.writeText("x") }
        }
        try {
            val items = (1..6).map { photo("p$it.jpg") }
            loader.setVisible(items)
            assertTrue("three workers should start", started.await(10, TimeUnit.SECONDS))
            Thread.sleep(150)
            assertEquals(3, active.get())
            release.countDown()
            assertTrue(loader.awaitIdle())

            assertEquals(6, finished.get())
            assertEquals(3, maxActive.get())
        } finally {
            release.countDown()
            loader.close()
        }
    }

    @Test
    fun newVisibleSetDropsOffscreenPendingWork() {
        val generated = Collections.synchronizedList(mutableListOf<String>())
        val started = CountDownLatch(3)
        val release = CountDownLatch(1)
        val loader = ThumbnailLoader(maxWorkers = 3) { item ->
            generated.add(item.path)
            started.countDown()
            release.await(10, TimeUnit.SECONDS)
            outputFile(item.path).also { it.writeText("x") }
        }
        try {
            val all = listOf("a", "b", "c", "d", "e", "f").map { photo("$it.jpg") }
            loader.setVisible(all)
            assertTrue(started.await(10, TimeUnit.SECONDS))
            // a, b, c are running; d, e, f are waiting. Scroll so only d and e remain visible.
            loader.setVisible(listOf(photo("d.jpg"), photo("e.jpg")))
            release.countDown()
            assertTrue(loader.awaitIdle())

            assertEquals(5, generated.size)
            assertEquals(
                setOf("/lib/a.jpg", "/lib/b.jpg", "/lib/c.jpg", "/lib/d.jpg", "/lib/e.jpg"),
                generated.toSet(),
            )
            assertFalse(generated.contains("/lib/f.jpg"))
        } finally {
            release.countDown()
            loader.close()
        }
    }

    @Test
    fun failedPhotoIsReportedAndNotRetried() {
        val attempts = AtomicInteger(0)
        val failedCount = AtomicInteger(0)
        val readyCount = AtomicInteger(0)
        val failed = CountDownLatch(1)
        val loader = ThumbnailLoader(maxWorkers = 2) { _ ->
            attempts.incrementAndGet()
            null
        }
        loader.onFailed = { _ ->
            failedCount.incrementAndGet()
            failed.countDown()
        }
        loader.onReady = { _, _ -> readyCount.incrementAndGet() }
        try {
            loader.setVisible(listOf(photo("bad.jpg")))
            assertTrue(loader.awaitIdle())
            assertTrue(failed.await(5, TimeUnit.SECONDS))

            loader.setVisible(listOf(photo("bad.jpg")))
            assertTrue(loader.awaitIdle())
            Thread.sleep(100)

            assertEquals(1, attempts.get())
            assertEquals(1, failedCount.get())
            assertEquals(0, readyCount.get())
        } finally {
            loader.close()
        }
    }

    @Test
    fun exceptionFromGenerateCountsAsFailure() {
        val failed = CountDownLatch(1)
        val loader = ThumbnailLoader(maxWorkers = 1) { throw IllegalStateException("boom") }
        loader.onFailed = { failed.countDown() }
        try {
            loader.setVisible(listOf(photo("bad.jpg")))
            assertTrue(loader.awaitIdle())
            assertTrue(failed.await(5, TimeUnit.SECONDS))
        } finally {
            loader.close()
        }
    }

    @Test
    fun duplicatePathsInVisibleListAreGeneratedOnce() {
        val attempts = AtomicInteger(0)
        val loader = ThumbnailLoader(maxWorkers = 2) { item ->
            attempts.incrementAndGet()
            outputFile(item.path).also { it.writeText("x") }
        }
        try {
            val a = photo("a.jpg")
            loader.setVisible(listOf(a, a, photo("b.jpg"), a))
            assertTrue(loader.awaitIdle())
            assertEquals(2, attempts.get())
        } finally {
            loader.close()
        }
    }

    @Test
    fun closeStopsWorkAndIgnoresLaterRequests() {
        val attempts = AtomicInteger(0)
        val loader = ThumbnailLoader(maxWorkers = 2) { item ->
            attempts.incrementAndGet()
            outputFile(item.path).also { it.writeText("x") }
        }
        loader.close()
        loader.setVisible(listOf(photo("a.jpg"), photo("b.jpg")))
        assertTrue(loader.awaitIdle(500))
        assertEquals(0, attempts.get())
    }
}
