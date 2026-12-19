package com.photoalbum.photo_gallery.ui.grid

import com.photoalbum.photo_gallery.data.model.PhotoItem
import kotlin.math.max

data class GridItem(val photo: PhotoItem, val widthDp: Float)

data class GridRow(val items: List<GridItem>, val heightDp: Float)

/** One item in the lazy list: a date header (rowIndex < 0) or a row of photos. */
data class TimelineEntry(
    val sectionIndex: Int,
    val rowIndex: Int,
    val startDp: Float,
    val heightDp: Float,
) {
    val isHeader: Boolean get() = rowIndex < 0
}

data class GridLayout(
    val widthDp: Float,
    val rowHeightDp: Float,
    val rowsBySection: List<List<GridRow>>,
    val sectionStartsDp: List<Float>,
    val entries: List<TimelineEntry>,
    val totalHeightDp: Float,
)

/**
 * Justified row layout, matching the Flutter PhotoGrid._buildRows.
 * Every row has the target height. Each tile keeps its aspect ratio and is
 * capped at the available width. Rows wrap when the next tile would overflow.
 * The last row is not stretched.
 */
object JustifiedLayout {
    const val SPACING_DP = 2f
    const val H_PADDING_DP = 2f
    const val HEADER_HEIGHT_DP = 46f

    fun buildRows(
        photos: List<PhotoItem>,
        layoutWidthDp: Float,
        rowHeightDp: Float,
        aspectRatio: (PhotoItem) -> Double,
    ): List<GridRow> {
        if (photos.isEmpty()) return emptyList()
        val availableWidth = max(1.0, (layoutWidthDp - H_PADDING_DP * 2).toDouble()).toFloat()
        val rows = mutableListOf<GridRow>()
        var current = mutableListOf<GridItem>()
        var currentWidth = 0f

        for (photo in photos) {
            val raw = aspectRatio(photo)
            val ratio = if (raw.isFinite() && raw > 0.0) raw else 1.0
            val itemWidth = (rowHeightDp * ratio).toFloat().coerceIn(1f, availableWidth)
            val gap = if (current.isEmpty()) 0f else SPACING_DP
            if (current.isNotEmpty() && currentWidth + gap + itemWidth > availableWidth) {
                rows.add(GridRow(current, rowHeightDp))
                current = mutableListOf()
                currentWidth = 0f
            }
            currentWidth += (if (current.isEmpty()) 0f else SPACING_DP) + itemWidth
            current.add(GridItem(photo, itemWidth))
        }
        if (current.isNotEmpty()) rows.add(GridRow(current, rowHeightDp))
        return rows
    }

    fun build(
        sections: List<DateSection>,
        layoutWidthDp: Float,
        rowHeightDp: Float,
        aspectRatio: (PhotoItem) -> Double,
    ): GridLayout {
        val rowsBySection = sections.map { buildRows(it.photos, layoutWidthDp, rowHeightDp, aspectRatio) }
        val sectionStarts = mutableListOf<Float>()
        val entries = mutableListOf<TimelineEntry>()
        var offset = 0f
        for ((sectionIndex, rows) in rowsBySection.withIndex()) {
            sectionStarts.add(offset)
            entries.add(TimelineEntry(sectionIndex, -1, offset, HEADER_HEIGHT_DP))
            offset += HEADER_HEIGHT_DP
            for ((rowIndex, row) in rows.withIndex()) {
                entries.add(TimelineEntry(sectionIndex, rowIndex, offset, row.heightDp + SPACING_DP))
                offset += row.heightDp + SPACING_DP
            }
        }
        return GridLayout(
            widthDp = layoutWidthDp,
            rowHeightDp = rowHeightDp,
            rowsBySection = rowsBySection,
            sectionStartsDp = sectionStarts,
            entries = entries,
            totalHeightDp = offset,
        )
    }
}
