package com.photoalbum.photo_gallery.data

data class PhotoNotes(
    val tags: List<String> = emptyList(),
    val comment: String = "",
)

data class Photo(
    val path: String,
    val name: String,
    val album: String,
    val sizeBytes: Long,
    val modifiedAt: Long,
    val isVideo: Boolean,
    val aspectRatio: Double = 1.0,
    val dateTaken: Long? = null,
    val exifDateTaken: Long? = null,
    val isFavorite: Boolean = false,
    val tags: List<String> = emptyList(),
    val comment: String = "",
    val rotation: Int = 0,
    val hasDateOverride: Boolean = false,
)
