package com.photoalbum.photo_gallery.data

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Matrix
import android.media.MediaMetadataRetriever
import androidx.exifinterface.media.ExifInterface
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.sync.Semaphore
import kotlinx.coroutines.sync.withPermit
import kotlinx.coroutines.withContext
import java.io.File
import java.io.FileOutputStream
import kotlin.math.roundToInt

class ThumbnailStore(context: Context) {
    private val cacheDir = File(context.filesDir, "thumbnails")
    private val semaphore = Semaphore(3)

    fun key(photo: Photo): String {
        val raw = "${photo.path}|${photo.sizeBytes}|${photo.modifiedAt}"
        var hash = 0x811c9dc5L
        for (char in raw) {
            hash = hash xor char.code.toLong()
            hash = (hash * 0x01000193L) and 0xFFFFFFFFL
        }
        return hash.toString(16)
    }

    private fun targetFile(photo: Photo): File = File(cacheDir, "${key(photo)}.jpg")

    suspend fun get(photo: Photo): File? = withContext(Dispatchers.IO) {
        val target = targetFile(photo)
        if (target.exists() && target.length() > 0L) return@withContext target
        semaphore.withPermit {
            if (target.exists() && target.length() > 0L) return@withPermit target
            if (!cacheDir.exists() && !cacheDir.mkdirs()) return@withPermit null
            val temp = File(cacheDir, "${target.name}.${System.nanoTime()}.tmp")
            try {
                val ok = if (photo.isVideo) {
                    generateVideo(photo.path, temp)
                } else {
                    generateImage(photo.path, temp)
                }
                if (!ok || !temp.exists() || temp.length() <= 0L) {
                    temp.delete()
                    return@withPermit null
                }
                if (target.exists()) target.delete()
                if (temp.renameTo(target)) {
                    target
                } else {
                    temp.delete()
                    null
                }
            } catch (_: Throwable) {
                temp.delete()
                null
            }
        }
    }

    private fun generateImage(path: String, output: File): Boolean {
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeFile(path, bounds)
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return false
        val sample = inSampleSize(bounds.outWidth, bounds.outHeight, MAX_EDGE)
        val options = BitmapFactory.Options().apply { inSampleSize = sample }
        val decoded = BitmapFactory.decodeFile(path, options) ?: return false

        var orientation = ExifInterface.ORIENTATION_NORMAL
        try {
            orientation = ExifInterface(path).getAttributeInt(
                ExifInterface.TAG_ORIENTATION,
                ExifInterface.ORIENTATION_NORMAL,
            )
        } catch (_: Throwable) {
        }

        var rotated: Bitmap? = null
        try {
            val oriented = applyOrientation(decoded, orientation)
            rotated = oriented
            val scaled = scaleToMax(oriented, MAX_EDGE)
            try {
                FileOutputStream(output).use { stream ->
                    return scaled.compress(Bitmap.CompressFormat.JPEG, 78, stream)
                }
            } finally {
                if (scaled !== rotated) scaled.recycle()
            }
        } catch (_: Throwable) {
            return false
        } finally {
            if (rotated != null && rotated !== decoded && !rotated.isRecycled) {
                rotated.recycle()
            }
            if (!decoded.isRecycled) decoded.recycle()
        }
    }

    private fun generateVideo(path: String, output: File): Boolean {
        val retriever = MediaMetadataRetriever()
        try {
            retriever.setDataSource(path)
            val frame = retriever.getFrameAtTime(
                1_000_000L,
                MediaMetadataRetriever.OPTION_CLOSEST_SYNC,
            ) ?: retriever.getFrameAtTime(0L) ?: return false
            val scaled = scaleToMax(frame, MAX_EDGE)
            try {
                FileOutputStream(output).use { stream ->
                    return scaled.compress(Bitmap.CompressFormat.JPEG, 78, stream)
                }
            } finally {
                if (scaled !== frame) scaled.recycle()
                if (!frame.isRecycled) frame.recycle()
            }
        } catch (_: Throwable) {
            return false
        } finally {
            try {
                retriever.release()
            } catch (_: Throwable) {
            }
        }
    }

    private fun inSampleSize(width: Int, height: Int, maxEdge: Int): Int {
        var sample = 1
        var w = width
        var h = height
        while (w / 2 >= maxEdge && h / 2 >= maxEdge) {
            w /= 2
            h /= 2
            sample *= 2
        }
        return sample
    }

    private fun scaleToMax(source: Bitmap, maxEdge: Int): Bitmap {
        val longest = maxOf(source.width, source.height)
        if (longest <= maxEdge) return source
        val scale = maxEdge.toFloat() / longest.toFloat()
        val width = maxOf(1, (source.width * scale).roundToInt())
        val height = maxOf(1, (source.height * scale).roundToInt())
        return Bitmap.createScaledBitmap(source, width, height, true)
    }

    private fun applyOrientation(source: Bitmap, orientation: Int): Bitmap {
        val matrix = Matrix()
        when (orientation) {
            ExifInterface.ORIENTATION_FLIP_HORIZONTAL -> matrix.setScale(-1f, 1f)
            ExifInterface.ORIENTATION_ROTATE_180 -> matrix.setRotate(180f)
            ExifInterface.ORIENTATION_FLIP_VERTICAL -> {
                matrix.setRotate(180f)
                matrix.postScale(-1f, 1f)
            }
            ExifInterface.ORIENTATION_TRANSPOSE -> {
                matrix.setRotate(90f)
                matrix.postScale(-1f, 1f)
            }
            ExifInterface.ORIENTATION_ROTATE_90 -> matrix.setRotate(90f)
            ExifInterface.ORIENTATION_TRANSVERSE -> {
                matrix.setRotate(270f)
                matrix.postScale(-1f, 1f)
            }
            ExifInterface.ORIENTATION_ROTATE_270 -> matrix.setRotate(270f)
            else -> return source
        }
        return Bitmap.createBitmap(
            source,
            0,
            0,
            source.width,
            source.height,
            matrix,
            true,
        )
    }

    companion object {
        private const val MAX_EDGE = 384
    }
}
