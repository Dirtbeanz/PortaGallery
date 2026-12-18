package com.photoalbum.photo_gallery.data

data class Photo(
    val path: String,
    val name: String,
    val album: String,
    val sizeBytes: Long,
    val modifiedAt: Long,
    val isVideo: Boolean,
    val aspectRatio: Double = 1.0,
    val dateTaken: Long? = null,
)
