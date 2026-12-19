package com.photoalbum.photo_gallery.platform

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Matrix
import android.media.MediaMetadataRetriever
import com.photoalbum.photo_gallery.data.metadata.JpegInspector
import com.photoalbum.photo_gallery.data.model.PhotoItem
import com.photoalbum.photo_gallery.data.thumb.ThumbnailGenerator
import java.io.ByteArrayOutputStream
import java.io.File
import kotlin.math.max

/**
 * Android thumbnail generator: BitmapFactory for images, MediaMetadataRetriever
 * for videos. Scale to longest side 320. JPEG quality 70 for decoded sources,
 * quality 80 for rotated embedded thumbnails. Spec section 3.4.
 */
class AndroidThumbnailGenerator : ThumbnailGenerator {

    override fun rotateJpeg(jpeg: ByteArray, orientation: Int): ByteArray? {
        if (orientation != 3 && orientation != 6 && orientation != 8) return null
        return try {
            val bitmap = BitmapFactory.decodeByteArray(jpeg, 0, jpeg.size) ?: return null
            val rotated = rotate(bitmap, orientation) ?: return null
            val out = ByteArrayOutputStream()
            rotated.compress(Bitmap.CompressFormat.JPEG, EMBEDDED_QUALITY, out)
            if (rotated !== bitmap) rotated.recycle()
            bitmap.recycle()
            out.toByteArray().takeIf { it.isNotEmpty() }
        } catch (_: Exception) {
            null
        }
    }

    override fun decodeThumbnail(item: PhotoItem): ByteArray? {
        return try {
            if (item.isVideo) videoFrame(item.path) else imageThumbnail(item.path)
        } catch (_: Exception) {
            null
        }
    }

    private fun imageThumbnail(path: String): ByteArray? {
        val file = File(path)
        if (!file.isFile) return null
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeFile(path, bounds)
        val width = bounds.outWidth
        val height = bounds.outHeight
        if (width <= 0 || height <= 0 || width > 100000 || height > 100000) return null
        if (width.toLong() * height.toLong() > 200_000_000L) return null

        val longest = max(width, height)
        var sample = 1
        while (longest / (sample * 2) >= TARGET_SIDE) sample *= 2

        val options = BitmapFactory.Options().apply { inSampleSize = sample }
        val decoded = BitmapFactory.decodeFile(path, options) ?: return null
        val orientation = JpegInspector.readOrientation(file)
        val oriented = rotate(decoded, orientation) ?: decoded
        val scaled = scaleToTarget(oriented) ?: oriented
        val out = ByteArrayOutputStream()
        scaled.compress(Bitmap.CompressFormat.JPEG, DECODED_QUALITY, out)
        if (scaled !== oriented) scaled.recycle()
        if (oriented !== decoded) oriented.recycle()
        decoded.recycle()
        return out.toByteArray().takeIf { it.isNotEmpty() }
    }

    private fun videoFrame(path: String): ByteArray? {
        val retriever = MediaMetadataRetriever()
        return try {
            retriever.setDataSource(path)
            val frame = retriever.getFrameAtTime(1_000_000L) ?: return null
            val scaled = scaleToTarget(frame) ?: frame
            val out = ByteArrayOutputStream()
            scaled.compress(Bitmap.CompressFormat.JPEG, DECODED_QUALITY, out)
            if (scaled !== frame) scaled.recycle()
            frame.recycle()
            out.toByteArray().takeIf { it.isNotEmpty() }
        } finally {
            try {
                retriever.release()
            } catch (_: Exception) {
            }
        }
    }

    private fun rotate(bitmap: Bitmap, orientation: Int): Bitmap? {
        val degrees = when (orientation) {
            3 -> 180f
            6 -> 90f
            8 -> 270f
            else -> return bitmap
        }
        val matrix = Matrix().apply { postRotate(degrees) }
        return Bitmap.createBitmap(bitmap, 0, 0, bitmap.width, bitmap.height, matrix, true)
    }

    private fun scaleToTarget(bitmap: Bitmap): Bitmap? {
        val longest = max(bitmap.width, bitmap.height)
        if (longest <= TARGET_SIDE) return null
        val scale = TARGET_SIDE.toFloat() / longest
        val w = max(1, (bitmap.width * scale).toInt())
        val h = max(1, (bitmap.height * scale).toInt())
        return Bitmap.createScaledBitmap(bitmap, w, h, true)
    }

    companion object {
        const val TARGET_SIDE = 320
        const val DECODED_QUALITY = 70
        const val EMBEDDED_QUALITY = 80
    }
}
