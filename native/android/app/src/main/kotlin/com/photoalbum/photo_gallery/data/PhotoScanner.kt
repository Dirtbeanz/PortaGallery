package com.photoalbum.photo_gallery.data

import android.graphics.BitmapFactory
import androidx.exifinterface.media.ExifInterface
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.withContext
import java.io.File
import java.text.SimpleDateFormat
import java.util.Locale

object PhotoScanner {
    private val imageExtensions = setOf(
        ".jpg", ".jpeg", ".jpe", ".png", ".gif", ".bmp", ".webp",
        ".heic", ".heif", ".avif", ".tif", ".tiff", ".jfif",
        ".jp2", ".j2k", ".jxl", ".svg", ".ico", ".cur",
        ".psd", ".psb", ".mpo", ".insp",
        ".raw", ".dng", ".cr2", ".cr3", ".crw", ".nef", ".nrw", ".arw",
        ".srf", ".sr2", ".orf", ".rw2", ".pef", ".raf", ".3fr", ".fff",
        ".mef", ".mos", ".mrw", ".x3f", ".erf", ".rwl", ".kdc", ".dcr",
        ".ari", ".srw", ".iiq", ".r3d", ".ptx", ".cap", ".rwz",
    )

    private val videoExtensions = setOf(
        ".mp4", ".mov", ".avi", ".mkv", ".webm", ".m4v", ".3gp", ".3gpp",
        ".wmv", ".flv", ".f4v", ".mpg", ".mpeg", ".m2ts", ".mts", ".ts",
        ".ogv", ".ogg", ".vob", ".asf", ".rm", ".rmvb",
    )

    private val jpegDateExtensions = setOf(".jpg", ".jpeg", ".jpe", ".jfif")
    private const val VIDEO_DEFAULT_ASPECT = 16.0 / 9.0

    private fun extensionOf(name: String): String {
        val index = name.lastIndexOf('.')
        return if (index <= 0) "" else name.substring(index).lowercase(Locale.US)
    }

    fun isSupported(name: String): Boolean {
        val ext = extensionOf(name)
        return ext in imageExtensions || ext in videoExtensions
    }

    private fun isVideo(name: String): Boolean = extensionOf(name) in videoExtensions

    suspend fun scan(rootPath: String, showHidden: Boolean): List<Photo> =
        withContext(Dispatchers.IO) {
            val root = File(rootPath).absoluteFile
            val rootPathNormalized = if (root.path.length > 1) {
                root.path.trimEnd('/')
            } else {
                root.path
            }
            val rootPrefix = if (rootPathNormalized.endsWith(File.separator)) {
                rootPathNormalized
            } else {
                rootPathNormalized + File.separator
            }
            val photos = ArrayList<Photo>()
            val stack = ArrayDeque<File>()
            stack.addLast(root)

            while (stack.isNotEmpty()) {
                currentCoroutineContext().ensureActive()
                val dir = stack.removeLast()
                val entries = try {
                    dir.listFiles()
                } catch (_: Throwable) {
                    null
                } ?: continue

                if (!showHidden && entries.any { it.isFile && it.name == ".nomedia" }) {
                    continue
                }

                for (entry in entries) {
                    currentCoroutineContext().ensureActive()
                    val name = entry.name
                    if (!showHidden && name.startsWith(".")) continue
                    if (entry.isDirectory) {
                        if (name == ".trash") continue
                        stack.addLast(entry)
                        continue
                    }
                    if (!entry.isFile || !isSupported(name)) continue

                    try {
                        val ext = extensionOf(name)
                        val video = isVideo(name)
                        val parent = entry.parentFile?.absolutePath ?: rootPathNormalized
                        val album = when {
                            parent == rootPathNormalized -> ""
                            parent.startsWith(rootPrefix) ->
                                parent.substring(rootPrefix.length)
                            else -> ""
                        }
                        var aspectRatio = if (video) VIDEO_DEFAULT_ASPECT else 1.0
                        var dateTaken: Long? = null
                        if (!video) {
                            val meta = readImageMeta(entry.path, ext)
                            aspectRatio = meta.first
                            dateTaken = meta.second
                        }
                        photos.add(
                            Photo(
                                path = entry.absolutePath,
                                name = name,
                                album = album,
                                sizeBytes = entry.length(),
                                modifiedAt = entry.lastModified(),
                                isVideo = video,
                                aspectRatio = aspectRatio,
                                dateTaken = dateTaken,
                                exifDateTaken = dateTaken,
                            )
                        )
                    } catch (_: Throwable) {
                        // Skip unreadable files instead of failing the whole scan.
                    }
                }
            }
            photos.sortByDescending { it.modifiedAt }
            photos
        }

    private fun readImageMeta(path: String, ext: String): Pair<Double, Long?> {
        val options = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        try {
            BitmapFactory.decodeFile(path, options)
        } catch (_: Throwable) {
        }
        var width = options.outWidth
        var height = options.outHeight
        var dateTaken: Long? = null
        if (ext in jpegDateExtensions) {
            try {
                val exif = ExifInterface(path)
                val orientation = exif.getAttributeInt(
                    ExifInterface.TAG_ORIENTATION,
                    ExifInterface.ORIENTATION_NORMAL,
                )
                if (orientation in 5..8) {
                    val temp = width
                    width = height
                    height = temp
                }
                val raw = exif.getAttribute(ExifInterface.TAG_DATETIME_ORIGINAL)?.trim()
                    ?: exif.getAttribute(ExifInterface.TAG_DATETIME)?.trim()
                if (!raw.isNullOrEmpty()) {
                    val format = SimpleDateFormat("yyyy:MM:dd HH:mm:ss", Locale.US)
                    format.isLenient = false
                    dateTaken = format.parse(raw)?.time
                }
            } catch (_: Throwable) {
            }
        }
        val ratio = if (width > 0 && height > 0) {
            width.toDouble() / height.toDouble()
        } else {
            1.0
        }
        return (if (ratio.isFinite() && ratio > 0.0) ratio else 1.0) to dateTaken
    }
}
