package com.photoalbum.photo_gallery.data.diagnostics

import java.io.File
import java.nio.file.Files
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

class DiagnosticLogTest {
    private lateinit var dir: File

    @Before
    fun setUp() {
        dir = Files.createTempDirectory("diag").toFile()
    }

    @After
    fun tearDown() {
        dir.deleteRecursively()
    }

    @Test
    fun startCreatesSessionFileAndLogAppendsTimestampedLines() {
        val now = 1_700_000_000_000L
        val log = DiagnosticLog(dir, clock = { now })
        val file = log.start()
        assertNotNull(file)
        assertEquals(file!!.path, log.logPath)
        assertTrue(file.readText().contains("--- PortaGallery session "))

        log.log("hello")
        log.recordScanSummary("/lib", 3, 2, 1)
        val text = file.readText()
        assertTrue(text.contains(" hello\n"))
        assertTrue(text.contains(" SCAN library=/lib scanned=3 cacheLoaded=2 duplicates=1\n"))
        assertEquals(file.path, log.logPath)
    }

    @Test
    fun rotationKeepsOnlyTheAllowedLogFiles() {
        File(dir, "portagallery-2020-01-01T00-00-00.log").writeText("oldest")
        File(dir, "portagallery-2021-01-01T00-00-00.log").writeText("older")
        File(dir, "portagallery-2022-01-01T00-00-00.log").writeText("old")
        val log = DiagnosticLog(dir, maxFiles = 2, clock = { 1_700_000_000_000L })
        val file = log.start()!!
        val logs = dir.listFiles()!!.filter { it.name.endsWith(".log") }
        assertEquals(2, logs.size)
        assertTrue(file in logs)
        assertTrue(File(dir, "portagallery-2022-01-01T00-00-00.log").isFile)
        assertTrue(!File(dir, "portagallery-2020-01-01T00-00-00.log").exists())
        assertTrue(!File(dir, "portagallery-2021-01-01T00-00-00.log").exists())
    }

    @Test
    fun logTruncatesWhenOverSizeLimit() {
        val log = DiagnosticLog(dir, maxBytes = 50, clock = { 1_700_000_000_000L })
        val file = log.start()!!
        file.writeText("x".repeat(200))
        log.log("after truncation")
        val text = file.readText()
        assertTrue(text.startsWith("--- log truncated (size limit) ---\n"))
        assertTrue(text.contains("after truncation"))
    }
}
