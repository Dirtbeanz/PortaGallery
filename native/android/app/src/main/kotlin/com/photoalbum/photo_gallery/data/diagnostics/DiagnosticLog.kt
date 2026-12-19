package com.photoalbum.photo_gallery.data.diagnostics

import java.io.File
import java.time.Instant
import java.time.LocalDateTime
import java.time.ZoneId
import java.time.format.DateTimeFormatter

/**
 * Bounded diagnostic log next to the config folder. Matches the Flutter
 * DiagnosticLogService limits: 512 KB per file and at most 2 log files.
 */
class DiagnosticLog(
    private val logDir: File,
    private val maxBytes: Int = MAX_BYTES,
    private val maxFiles: Int = MAX_FILES,
    private val clock: () -> Long = System::currentTimeMillis,
) {
    @Volatile
    private var file: File? = null

    val logPath: String?
        get() = file?.path

    @Synchronized
    fun start(): File? {
        file?.let { return it }
        return try {
            if (!logDir.isDirectory && !logDir.mkdirs() && !logDir.isDirectory) return null
            val stamp = LocalDateTime.ofInstant(Instant.ofEpochMilli(clock()), ZoneId.systemDefault())
                .format(STAMP_FORMAT)
            val candidate = File(logDir, "portagallery-$stamp.log")
            rotate(candidate)
            candidate.writeText(
                "--- PortaGallery session $stamp (${System.getProperty("os.name")} " +
                    "${System.getProperty("os.version")}) ---\n",
            )
            file = candidate
            candidate
        } catch (_: Exception) {
            null
        }
    }

    private fun rotate(keep: File) {
        val files = logDir.listFiles()
            ?.filter { it.isFile && it.name.endsWith(".log") }
            ?.sortedByDescending { it.path }
            .orEmpty()
        var kept = 0
        for (f in files) {
            if (f.path == keep.path) continue
            kept++
            if (kept >= maxFiles) {
                try {
                    f.delete()
                } catch (_: Exception) {
                }
            }
        }
    }

    @Synchronized
    fun log(message: String) {
        val target = file ?: return
        try {
            val timestamp = LocalDateTime.ofInstant(Instant.ofEpochMilli(clock()), ZoneId.systemDefault())
                .format(LINE_FORMAT)
            if (target.length() > maxBytes) {
                target.writeText("--- log truncated (size limit) ---\n")
            }
            target.appendText("$timestamp $message\n")
        } catch (_: Exception) {
        }
    }

    fun recordScanSummary(
        libraryPath: String,
        scannedCount: Int,
        cacheCount: Int,
        duplicateCount: Int,
    ) {
        log(
            "SCAN library=$libraryPath scanned=$scannedCount " +
                "cacheLoaded=$cacheCount duplicates=$duplicateCount",
        )
    }

    companion object {
        const val MAX_BYTES = 512 * 1024
        const val MAX_FILES = 2
        private val STAMP_FORMAT = DateTimeFormatter.ofPattern("yyyy-MM-dd'T'HH-mm-ss")
        private val LINE_FORMAT = DateTimeFormatter.ofPattern("yyyy-MM-dd'T'HH:mm:ss")
    }
}
