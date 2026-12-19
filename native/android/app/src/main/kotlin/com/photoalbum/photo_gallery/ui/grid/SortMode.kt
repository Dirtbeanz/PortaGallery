package com.photoalbum.photo_gallery.ui.grid

import com.photoalbum.photo_gallery.data.model.PhotoItem

enum class SortField { NAME, DATE_MODIFIED, DATE_TAKEN, SIZE }

enum class SortOrder { ASCENDING, DESCENDING }

/** Sort choice and label, matching the Flutter SortMode. */
data class SortMode(
    val field: SortField = SortField.DATE_TAKEN,
    val order: SortOrder = SortOrder.DESCENDING,
) {
    val label: String
        get() = fieldLabel(this.field) + " " + if (order == SortOrder.ASCENDING) "↑" else "↓"

    private fun fieldLabel(field: SortField): String = when (field) {
        SortField.NAME -> "Name"
        SortField.DATE_MODIFIED -> "Date modified"
        SortField.DATE_TAKEN -> "Date taken"
        SortField.SIZE -> "Size"
    }
}

object PhotoSorter {
    /** Same key rules as the Flutter GalleryProvider._applySort. */
    fun sort(photos: List<PhotoItem>, mode: SortMode): List<PhotoItem> {
        val comparator = when (mode.field) {
            SortField.NAME -> compareBy<PhotoItem> { it.name.lowercase() }
            SortField.DATE_MODIFIED -> compareBy { it.modifiedAtMs }
            SortField.DATE_TAKEN -> compareBy { it.dateTakenMs ?: it.modifiedAtMs }
            SortField.SIZE -> compareBy { it.sizeBytes }
        }
        val ordered = if (mode.order == SortOrder.ASCENDING) comparator else comparator.reversed()
        return photos.sortedWith(ordered)
    }
}
