package com.photoalbum.photo_gallery.data.thumb

import com.photoalbum.photo_gallery.data.metadata.JpegInspector
import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File
import java.io.FileOutputStream
import java.nio.file.AtomicMoveNotSupportedException
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.util.concurrent.Semaphore
import kotlin.math.abs
import kotlin.math.max

/** Makes thumbnail JPEG bytes. Implemented per platform. */
interface ThumbnailGenerator {
    /** Decode the source, apply orientation, scale to longest side 320, JPEG quality 70. */
    fun decodeThumbnail(item: PhotoItem): ByteArray?

    /** Rotate JPEG bytes for EXIF orientation 3, 6 or 8. Null when not possible. */
    fun rotateJpeg(jpeg: ByteArray, orientation: Int): ByteArray?
}

/**
 * Thumbnail cache folder. Rules: spec section 3.4.
 * Existing valid files are reused. Bad aspect ratio files are rebuilt.
 * Embedded EXIF thumbnails are used when they are at least 128 px and no
 * larger than 2 MB. Files are written atomically. At most three jobs run.
 */
class ThumbnailCache(
    private val dir: File,
    private val generator: ThumbnailGenerator,
    maxConcurrent: Int = MAX_CONCURRENT,
) {
    private val permits = Semaphore(maxConcurrent)

    fun targetFor(item: PhotoItem): File =
        ThumbnailKey.target(dir, item.path, item.sizeBytes, item.modifiedAtMs)

    /**
     * Returns the cached thumbnail file, generating it when needed.
     * [trustedRatio] is the known width/height ratio of the original, if any.
     * Returns null when no thumbnail can be made.
     */
    fun get(item: PhotoItem, trustedRatio: Double? = null): File? {
        val target = targetFor(item)
        if (target.isFile) {
            if (cachedThumbnailIsValid(target, item, trustedRatio)) return target
            target.delete()
        }

        permits.acquire()
        try {
            if (target.isFile) return target
            val bytes = makeThumbnail(item) ?: return null
            if (bytes.isEmpty()) return null
            return if (writeAtomically(target, bytes)) target else null
        } finally {
            permits.release()
        }
    }

    /**
     * Checks a cached thumbnail before the grid shows it. Rules from the
     * Flutter _readCachedThumbnails: when the original's aspect ratio is
     * known, compare against it. Otherwise compare the thumbnail against the
     * original's dimensions, and rebuild thumbnails whose original has an EXIF
     * rotation or flip that keeps the same aspect ratio.
     */
    private fun cachedThumbnailIsValid(
        target: File,
        item: PhotoItem,
        trustedRatio: Double?,
    ): Boolean {
        val dims = JpegInspector.readDimensions(target) ?: return false
        if (dims.width <= 0 || dims.height <= 0) return false
        val thumbRatio = dims.width.toDouble() / dims.height
        if (trustedRatio != null && trustedRatio > 0.0) {
            return abs(thumbRatio - trustedRatio) / trustedRatio <= RATIO_TOLERANCE
        }
        if (item.isVideo) return true
        val source = File(item.path)
        val original = JpegInspector.readDimensions(source)
        if (original != null && original.width > 0 && original.height > 0) {
            val originalRatio = original.width.toDouble() / original.height
            if (abs(thumbRatio - originalRatio) / originalRatio > RATIO_TOLERANCE) return false
        }
        return JpegInspector.readOrientation(source) !in UNSAFE_CACHED_ORIENTATIONS
    }

    private fun makeThumbnail(item: PhotoItem): ByteArray? {
        if (!item.isVideo) {
            val embedded = JpegInspector.readEmbeddedThumbnail(File(item.path))
            if (embedded != null) {
                val longest = max(embedded.width, embedded.height)
                if (longest >= EMBEDDED_MIN_SIDE && embedded.bytes.size <= EMBEDDED_MAX_BYTES) {
                    val out = when (embedded.orientation) {
                        1 -> embedded.bytes
                        3, 6, 8 -> generator.rotateJpeg(embedded.bytes, embedded.orientation)
                        else -> null
                    }
                    if (out != null && out.isNotEmpty()) return out
                }
            }
        }
        return generator.decodeThumbnail(item)?.takeIf { it.isNotEmpty() }
    }

    private fun writeAtomically(target: File, bytes: ByteArray): Boolean {
        val parent = target.parentFile ?: return false
        if (!parent.isDirectory && !parent.mkdirs() && !parent.isDirectory) return false
        var temp: File? = null
        return try {
            temp = File.createTempFile("thumb-", ".tmp", parent)
            FileOutputStream(temp).use { out ->
                out.write(bytes)
                out.flush()
                out.fd.sync()
            }
            try {
                Files.move(
                    temp.toPath(),
                    target.toPath(),
                    StandardCopyOption.REPLACE_EXISTING,
                    StandardCopyOption.ATOMIC_MOVE,
                )
            } catch (_: AtomicMoveNotSupportedException) {
                Files.move(temp.toPath(), target.toPath(), StandardCopyOption.REPLACE_EXISTING)
            }
            true
        } catch (_: Exception) {
            false
        } finally {
            if (temp != null && temp.exists()) temp.delete()
        }
    }

    companion object {
        const val MAX_CONCURRENT = 3
        const val EMBEDDED_MIN_SIDE = 128
        const val EMBEDDED_MAX_BYTES = 2 * 1024 * 1024
        const val RATIO_TOLERANCE = 0.05

        // Orientations 6 and 8 swap dimensions, so the ratio check catches
        // them. These keep the same dimensions but still change the pixels.
        private val UNSAFE_CACHED_ORIENTATIONS = setOf(2, 3, 4, 5, 7)
    }
}
