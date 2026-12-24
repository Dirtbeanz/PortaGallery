package com.photoalbum.photo_gallery.data.duplicates

import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File
import java.nio.file.Files
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

class DuplicateFinderTest {
    private lateinit var root: File

    @Before
    fun setUp() {
        root = Files.createTempDirectory("dups").toFile()
    }

    @After
    fun tearDown() {
        root.deleteRecursively()
    }

    private fun item(file: File): PhotoItem = PhotoItem(
        path = file.path,
        name = file.name,
        album = "",
        sizeBytes = file.length(),
        modifiedAtMs = file.lastModified(),
        isVideo = false,
    )

    @Test
    fun fnv1a64MatchesFlutterKnownValues() {
        // Values from the Flutter _fnv1a over the same bytes.
        assertEquals("cbf29ce484222325", DuplicateFinder.fnv1a64(ByteArray(0)))
        assertEquals("af63bd4c8601b7df", DuplicateFinder.fnv1a64(byteArrayOf(0)))
        assertEquals("af63bc4c8601b62c", DuplicateFinder.fnv1a64(byteArrayOf(1)))
        assertEquals("e71fa2190541574b", DuplicateFinder.fnv1a64("abc".toByteArray()))
    }

    @Test
    fun groupsIdenticalFilesAndIgnoresUniqueFiles() {
        val content = ByteArray(1000) { (it % 256).toByte() }
        val a = File(root, "a.jpg").apply { writeBytes(content) }
        val b = File(root, "b.jpg").apply { writeBytes(content) }
        val unique = File(root, "unique.jpg").apply { writeBytes(ByteArray(1000) { ((it * 7) % 256).toByte() }) }

        val progress = mutableListOf<Pair<Int, Int>>()
        val groups = DuplicateFinder.findDuplicates(listOf(item(a), item(b), item(unique))) { s, t ->
            progress.add(s to t)
        }

        assertEquals(1, groups.size)
        assertEquals(setOf("a.jpg", "b.jpg"), groups.first().map { it.name }.toSet())
        assertEquals(3 to 3, progress.last())
    }

    @Test
    fun sameSizeDifferentContentIsNotDuplicate() {
        val x = File(root, "x.jpg").apply { writeBytes(ByteArray(500) { 1 }) }
        val y = File(root, "y.jpg").apply { writeBytes(ByteArray(500) { 2 }) }
        assertTrue(DuplicateFinder.findDuplicates(listOf(item(x), item(y))).isEmpty())
    }

    @Test
    fun differentSizesReportNoCandidates() {
        val one = File(root, "one.jpg").apply { writeBytes(byteArrayOf(1, 2, 3)) }
        val two = File(root, "two.jpg").apply { writeBytes(byteArrayOf(1, 2, 3, 4)) }
        val progress = mutableListOf<Pair<Int, Int>>()
        val groups = DuplicateFinder.findDuplicates(listOf(item(one), item(two))) { s, t ->
            progress.add(s to t)
        }
        assertTrue(groups.isEmpty())
        assertEquals(listOf(0 to 0), progress)
    }

    @Test
    fun largeFilesWithSameHeadAndTailMatchAndMiddleDoesNotCount() {
        // Files larger than 128 KB: only the first and last 64 KB are compared.
        val head = ByteArray(65536) { 7 }
        val tail = ByteArray(65536) { 9 }
        val first = File(root, "big1.jpg")
        val second = File(root, "big2.jpg")
        val third = File(root, "big3.jpg")
        first.outputStream().use { it.write(head); it.write(ByteArray(10_000) { 1 }); it.write(tail) }
        second.outputStream().use { it.write(head); it.write(ByteArray(10_000) { 2 }); it.write(tail) }
        third.outputStream().use { it.write(head); it.write(ByteArray(10_000) { 3 }); it.write(ByteArray(65536) { 8 }) }

        val groups = DuplicateFinder.findDuplicates(listOf(item(first), item(second), item(third)))
        assertEquals(1, groups.size)
        assertEquals(setOf("big1.jpg", "big2.jpg"), groups.first().map { it.name }.toSet())

        // Tail hash differs from head hash on long files.
        val sig = DuplicateFinder.signature(first.path)!!
        assertTrue(sig.startsWith("${first.length()}_"))
        assertNotEquals("", sig.split("_").last())
    }

    @Test
    fun usesCachedSignaturesAndStoresOnlyMisses() {
        val content = ByteArray(1000) { (it % 256).toByte() }
        val other = ByteArray(1000) { ((it * 7 + 3) % 256).toByte() }
        val a = File(root, "a.jpg").apply { writeBytes(content) }
        val b = File(root, "b.jpg").apply { writeBytes(content) }
        val c = File(root, "c.jpg").apply { writeBytes(other) }
        val d = File(root, "d.jpg").apply { writeBytes(other) }
        val photos = listOf(item(a), item(b), item(c), item(d))
        val stored = HashMap<String, String>()

        val first = DuplicateFinder.findDuplicates(photos, { _, _ -> }, null) { photo, sig ->
            stored[photo.path] = sig
        }
        assertEquals(2, first.size)
        assertEquals(4, stored.size)
        assertEquals(stored[a.path], stored[b.path])
        assertEquals(stored[c.path], stored[d.path])

        var storeCalls = 0
        val second = DuplicateFinder.findDuplicates(
            photos,
            { _, _ -> },
            { photo -> stored[photo.path] },
            { _, _ -> storeCalls++ },
        )
        assertEquals(2, second.size)
        assertEquals(0, storeCalls)

        stored.remove(a.path)
        var secondStoreCalls = 0
        val third = DuplicateFinder.findDuplicates(
            photos,
            { _, _ -> },
            { photo -> stored[photo.path] },
            { photo, sig ->
                secondStoreCalls++
                stored[photo.path] = sig
            },
        )
        assertEquals(2, third.size)
        assertEquals(1, secondStoreCalls)
    }

    @Test
    fun missingFileIsSkipped() {
        val missing = PhotoItem("/no/such/file.jpg", "file.jpg", "", 10, 0, false)
        assertTrue(DuplicateFinder.findDuplicates(listOf(missing, missing.copy(path = "/also/missing.jpg"))).isEmpty())
    }
}
