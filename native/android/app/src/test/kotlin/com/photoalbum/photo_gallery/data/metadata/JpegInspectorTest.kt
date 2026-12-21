package com.photoalbum.photo_gallery.data.metadata

import com.photoalbum.photo_gallery.TestFixtures
import java.io.File
import java.nio.file.Files
import org.junit.After
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

class JpegInspectorTest {
    private lateinit var root: File

    @Before
    fun setUp() {
        root = Files.createTempDirectory("jpeg-inspector-test").toFile()
    }

    @After
    fun tearDown() {
        root.deleteRecursively()
    }

    private fun write(name: String, bytes: ByteArray): File =
        File(root, name).apply { writeBytes(bytes) }

    @Test
    fun rawDimensionsIgnoreOrientation() {
        val bytes = TestFixtures.jpegWithDimensions(80, 40, orientation = 6)
        val dims = JpegInspector.jpegDimensionsRaw(bytes)!!

        assertEquals(80, dims.width)
        assertEquals(40, dims.height)
    }

    @Test
    fun displayDimensionsSwapForOrientations5to8() {
        listOf(1, 3).forEach { o ->
            val dims = JpegInspector.readDimensions(write("o$o.jpg", TestFixtures.jpegWithDimensions(80, 40, o)))!!
            assertEquals("orientation $o width", 80, dims.width)
            assertEquals("orientation $o height", 40, dims.height)
        }
        listOf(5, 6, 7, 8).forEach { o ->
            val dims = JpegInspector.readDimensions(write("o$o.jpg", TestFixtures.jpegWithDimensions(80, 40, o)))!!
            assertEquals("orientation $o width", 40, dims.width)
            assertEquals("orientation $o height", 80, dims.height)
        }
    }

    @Test
    fun readsOrientationFromFile() {
        assertEquals(6, JpegInspector.readOrientation(write("rot.jpg", TestFixtures.jpegWithDimensions(80, 40, 6))))
        assertEquals(1, JpegInspector.readOrientation(write("plain.jpg", TestFixtures.jpegWithDimensions(80, 40))))
    }

    @Test
    fun extractsEmbeddedExifThumbnail() {
        val bytes = TestFixtures.jpegWithEmbeddedThumb(orientation = 1, thumbWidth = 160, thumbHeight = 120)
        val file = write("withthumb.jpg", bytes)

        val result = JpegInspector.readEmbeddedThumbnail(file)

        assertNotNull(result)
        assertEquals(160, result!!.width)
        assertEquals(120, result.height)
        assertEquals(1, result.orientation)
        assertEquals(0xFF, result.bytes[0].toInt() and 0xFF)
        assertEquals(0xD8, result.bytes[1].toInt() and 0xFF)
        assertTrue(result.bytes.size >= 100)
    }

    @Test
    fun reportsOriginalOrientationWithEmbeddedThumbnail() {
        val file = write("rotated.jpg", TestFixtures.jpegWithEmbeddedThumb(orientation = 6))

        val result = JpegInspector.readEmbeddedThumbnail(file)

        assertNotNull(result)
        assertEquals(6, result!!.orientation)
    }

    @Test
    fun readsThumbnailThatSpansPastFirst64Kb() {
        val file = write(
            "large-thumb.jpg",
            TestFixtures.jpegWithEmbeddedThumb(thumbWidth = 160, thumbHeight = 120, thumbPadding = 70_000),
        )

        val result = JpegInspector.readEmbeddedThumbnail(file)

        assertNotNull(result)
        assertEquals(160, result!!.width)
        assertTrue(result.bytes.size > 65_536)
    }

    @Test
    fun noEmbeddedThumbnailOrMissingFileReturnsNull() {
        val plain = write("nothumb.jpg", byteArrayOf(0xFF.toByte(), 0xD8.toByte(), 0xFF.toByte(), 0xD9.toByte()))
        assertNull(JpegInspector.readEmbeddedThumbnail(plain))
        assertNull(JpegInspector.readEmbeddedThumbnail(File(root, "missing.jpg")))
    }

    @Test
    fun identifiesJpegAndHeicHeaders() {
        assertTrue(JpegInspector.isJpeg(TestFixtures.jpegWithDimensions(4, 4)))
        assertFalse(JpegInspector.isJpeg(ByteArray(4)))
        assertTrue(JpegInspector.isHeic(TestFixtures.heicWithExifDate("2020:01:01 00:00:00")))
        assertFalse(JpegInspector.isHeic(TestFixtures.jpegWithDimensions(4, 4)))
    }

    @Test
    fun embeddedThumbnailBytesAreTheOriginalThumbJpeg() {
        val source = TestFixtures.jpegWithEmbeddedThumb()
        val result = JpegInspector.readEmbeddedThumbnail(write("t.jpg", source))!!

        // Build the same thumb bytes independently: FF D8 + SOF(160x120) + 120 zero bytes + FF D9.
        val sof = byteArrayOf(
            0xFF.toByte(), 0xC0.toByte(), 0x00, 0x11, 0x08,
            0x00, 120.toByte(), 0x00, 160.toByte(), 0x03,
            0x01, 0x11, 0x00, 0x02, 0x11, 0x01, 0x03, 0x11, 0x01,
        )
        val expected = byteArrayOf(0xFF.toByte(), 0xD8.toByte()) + sof + ByteArray(120) +
            byteArrayOf(0xFF.toByte(), 0xD9.toByte())
        assertArrayEquals(expected, result.bytes)
    }

    private fun heicDims(spec: TestFixtures.HeicSizeSpec): JpegInspector.Dimensions? {
        val bytes = TestFixtures.heicWithSize(spec)
        val file = write("size.heic", bytes)
        val fromBytes = JpegInspector.dimensionsFromHeic(bytes)
        val fromFile = JpegInspector.readDimensions(file)
        assertEquals(fromBytes, fromFile)
        return fromFile
    }

    @Test
    fun readsHeicDimensions() {
        val plain = TestFixtures.HeicSizeSpec(width = 400, height = 300)
        var d = heicDims(plain)!!
        assertEquals(400, d.width)
        assertEquals(300, d.height)

        d = heicDims(plain.copy(orientation = 6))!!
        assertEquals(300, d.width)
        assertEquals(400, d.height)

        d = heicDims(plain.copy(orientation = 3))!!
        assertEquals(400, d.width)
        assertEquals(300, d.height)

        d = heicDims(plain.copy(irot = 1))!!
        assertEquals(300, d.width)
        assertEquals(400, d.height)

        d = heicDims(plain.copy(irot = 2))!!
        assertEquals(400, d.width)
        assertEquals(300, d.height)

        // EXIF orientation and irot both quarter-turn: swap only once.
        d = heicDims(plain.copy(orientation = 6, irot = 1))!!
        assertEquals(300, d.width)
        assertEquals(400, d.height)

        // ipma links the primary item to the second ispe, skipping the decoy.
        d = heicDims(plain.copy(decoyWidth = 100, decoyHeight = 50, orientation = 8))!!
        assertEquals(300, d.width)
        assertEquals(400, d.height)

        // The Exif item sits past a large padding in the 1 MB header read.
        d = heicDims(
            plain.copy(width = 640, height = 480, orientation = 6, extraPad = 128 * 1024),
        )!!
        assertEquals(480, d.width)
        assertEquals(640, d.height)

        assertNull(JpegInspector.dimensionsFromHeic(TestFixtures.heicWithExifDate("2019:07:04 12:34:56")))
        assertNull(JpegInspector.dimensionsFromHeic(TestFixtures.heicWithSize(TestFixtures.HeicSizeSpec())))
        assertNull(JpegInspector.dimensionsFromHeic(TestFixtures.heicWithSize(plain).copyOf(20)))
    }

    private fun rawDims(spec: TestFixtures.RawTiffSpec, name: String): JpegInspector.Dimensions? {
        val bytes = TestFixtures.rawTiffWithDimensions(spec)
        val file = write(name, bytes)
        val fromBytes = JpegInspector.dimensionsFromTiffRaw(bytes)
        val fromFile = JpegInspector.readDimensions(file)
        assertEquals(fromBytes, fromFile)
        return fromFile
    }

    @Test
    fun readsRawTiffDimensions() {
        val dng = TestFixtures.RawTiffSpec(width = 6000, height = 4000)
        var d = rawDims(dng, "photo.dng")!!
        assertEquals(6000, d.width)
        assertEquals(4000, d.height)

        d = rawDims(dng.copy(orientation = 6), "portrait.cr2")!!
        assertEquals(4000, d.width)
        assertEquals(6000, d.height)

        d = rawDims(dng.copy(bigEndian = true), "big.nef")!!
        assertEquals(6000, d.width)
        assertEquals(4000, d.height)

        // DNG: IFD0 holds a small preview, the SubIFD holds the full-size raw.
        val sub = TestFixtures.RawTiffSpec(
            width = 160,
            height = 120,
            subWidth = 6000,
            subHeight = 4000,
            orientation = 8,
        )
        d = rawDims(sub, "full.dng")!!
        assertEquals(4000, d.width)
        assertEquals(6000, d.height)

        // Exif PixelX/Y dimensions are used when ImageWidth/Length are absent.
        d = rawDims(TestFixtures.RawTiffSpec(exifWidth = 3000, exifHeight = 2000), "exif.arw")!!
        assertEquals(3000, d.width)
        assertEquals(2000, d.height)

        val orf = TestFixtures.RawTiffSpec(width = 4640, height = 3472, orfMagic = true)
        d = rawDims(orf, "photo.orf")!!
        assertEquals(4640, d.width)
        assertEquals(3472, d.height)

        assertNull(rawDims(TestFixtures.RawTiffSpec(orientation = 6), "empty.dng"))

        val png = write(
            "plain.png",
            byteArrayOf(0x89.toByte(), 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A),
        )
        assertNull(JpegInspector.readDimensions(png))
        assertNull(JpegInspector.readDimensions(File(root, "missing.dng")))
    }
}
