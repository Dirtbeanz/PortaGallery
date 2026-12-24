package com.photoalbum.photo_gallery.ui.grid

import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.time.Instant
import java.time.ZoneId

data class DateSection(val header: String, val photos: List<PhotoItem>)

/**
 * Groups photos into date sections. Rules match the Flutter
 * buildDateSections: the group date is the date taken when sorting by date
 * taken (modified time fallback), otherwise the modified time. Zoom 0 and 1
 * group by year, zoom 2 by month, zoom 3 and 4 by day.
 */
object DateGrouper {
    /** 0 = year (zoom 0 and 1), 1 = month (zoom 2), 2 = day (zoom 3 and 4). */
    fun groupLevel(zoomLevel: Int): Int = when {
        zoomLevel <= 1 -> 0
        zoomLevel == 2 -> 1
        else -> 2
    }

    fun dateKey(millis: Long, zoomLevel: Int): String {
        val date = Instant.ofEpochMilli(millis).atZone(ZoneId.systemDefault()).toLocalDate()
        return when (groupLevel(zoomLevel)) {
            0 -> date.year.toString()
            1 -> "${date.year}-${DateLabels.pad(date.monthValue)}"
            else -> "${date.year}-${DateLabels.pad(date.monthValue)}-${DateLabels.pad(date.dayOfMonth)}"
        }
    }

    fun buildSections(
        photos: List<PhotoItem>,
        mode: SortMode,
        zoomLevel: Int,
    ): List<DateSection> {
        if (photos.isEmpty()) return emptyList()
        val groups = LinkedHashMap<String, MutableList<PhotoItem>>()
        for (photo in photos) {
            val millis = if (mode.field == SortField.DATE_TAKEN) {
                photo.dateTakenMs ?: photo.modifiedAtMs
            } else {
                photo.modifiedAtMs
            }
            groups.getOrPut(dateKey(millis, zoomLevel)) { mutableListOf() }.add(photo)
        }
        val keys = groups.keys.sortedWith(
            if (mode.order == SortOrder.ASCENDING) {
                compareBy { it }
            } else {
                compareByDescending { it }
            },
        )
        return keys.map { key -> DateSection(DateLabels.sectionLabel(key), groups.getValue(key)) }
    }
}
