package com.photoalbum.photo_gallery.data.scan

/** Supported media extensions. Must match the Flutter app (spec section 4). */
object MediaTypes {
    val imageExtensions: Set<String> = setOf(
        ".jpg", ".jpeg", ".jpe", ".png", ".gif", ".bmp", ".webp",
        ".heic", ".heif", ".avif", ".tif", ".tiff", ".jfif",
        ".jp2", ".j2k", ".jxl", ".svg", ".ico", ".cur",
        ".psd", ".psb", ".mpo", ".insp",
        ".raw", ".dng", ".cr2", ".cr3", ".crw", ".nef", ".nrw", ".arw",
        ".srf", ".sr2", ".orf", ".rw2", ".pef", ".raf", ".3fr", ".fff",
        ".mef", ".mos", ".mrw", ".x3f", ".erf", ".rwl", ".kdc", ".dcr",
        ".ari", ".srw", ".iiq", ".r3d", ".ptx", ".cap", ".rwz",
    )

    val videoExtensions: Set<String> = setOf(
        ".mp4", ".mov", ".avi", ".mkv", ".webm", ".m4v", ".3gp", ".3gpp",
        ".wmv", ".flv", ".f4v", ".mpg", ".mpeg", ".m2ts", ".mts", ".ts",
        ".ogv", ".ogg", ".vob", ".asf", ".rm", ".rmvb",
    )

    private val rawExtensions: Set<String> = setOf(
        ".raw", ".dng", ".cr2", ".cr3", ".crw", ".nef", ".nrw", ".arw",
        ".srf", ".sr2", ".orf", ".rw2", ".pef", ".raf", ".3fr", ".fff",
        ".mef", ".mos", ".mrw", ".x3f", ".erf", ".rwl", ".kdc", ".dcr",
        ".ari", ".srw", ".iiq", ".r3d", ".ptx", ".cap", ".rwz",
    )

    fun extensionOf(name: String): String {
        val dot = name.lastIndexOf('.')
        if (dot <= 0) return ""
        return name.substring(dot).lowercase()
    }

    fun isSupported(nameOrPath: String): Boolean {
        val ext = extensionOf(nameOrPath)
        return ext in imageExtensions || ext in videoExtensions
    }

    fun isVideoPath(nameOrPath: String): Boolean = extensionOf(nameOrPath) in videoExtensions

    fun isRawPath(nameOrPath: String): Boolean = extensionOf(nameOrPath) in rawExtensions
}
