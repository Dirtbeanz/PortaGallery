package com.photoalbum.photo_gallery.ui.library

import com.photoalbum.photo_gallery.data.db.PhotoNote
import com.photoalbum.photo_gallery.data.model.PhotoItem

enum class GalleryTab(val label: String, val glyph: String) {
    PHOTOS("Photos", "▦"),
    ALBUMS("Albums", "▤"),
    FAVORITES("Favorites", "♥"),
    TRASH("Trash", "🗑"),
}

/** One folder album. Same fields as the Flutter Album model. */
data class Album(
    val name: String,
    val path: String,
    val coverPhotoPath: String,
    val photoCount: Int,
)

/** Search by file name, tags, and comments. Port of Flutter _applySearch. */
object LibrarySearch {
    fun matches(photo: PhotoItem, notes: PhotoNote?, query: String): Boolean {
        val q = query.trim().lowercase()
        if (q.isEmpty()) return true
        if (photo.name.lowercase().contains(q)) return true
        if (notes == null) return false
        if (notes.comment.lowercase().contains(q)) return true
        return notes.tags.any { it.lowercase().contains(q) }
    }

    fun filter(photos: List<PhotoItem>, notes: Map<String, PhotoNote>, query: String): List<PhotoItem> {
        if (query.trim().isEmpty()) return photos
        return photos.filter { matches(it, notes[it.path], query) }
    }
}

/** Builds folder albums. Port of Flutter _buildAlbums. */
object AlbumBuilder {
    fun title(path: String): String = if (path.isEmpty()) "Photos" else path.substringAfterLast('/')

    fun build(photos: List<PhotoItem>, topLevelFolders: List<String> = emptyList()): List<Album> {
        val map = linkedMapOf<String, MutableList<PhotoItem>>()
        for (photo in photos) {
            map.getOrPut(photo.album) { mutableListOf() }.add(photo)
        }
        for (folder in topLevelFolders) {
            map.getOrPut(folder) { mutableListOf() }
        }
        return map.entries.map { (path, items) ->
            Album(
                name = if (path.isEmpty()) "Photos" else path,
                path = path,
                coverPhotoPath = items.firstOrNull()?.path ?: "",
                photoCount = items.size,
            )
        }.sortedBy { it.name }
    }
}
