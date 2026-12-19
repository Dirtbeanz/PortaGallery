package com.photoalbum.photo_gallery.data.model

/** One image or video found in the library. Mirrors the Flutter PhotoItem. */
data class PhotoItem(
    val path: String,
    val name: String,
    val album: String,
    val sizeBytes: Long,
    val modifiedAtMs: Long,
    val isVideo: Boolean,
    val dateTakenMs: Long? = null,
    val aspectRatio: Double = 1.0,
)
