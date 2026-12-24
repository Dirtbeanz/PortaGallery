package com.photoalbum.photo_gallery.ui.grid

import com.photoalbum.photo_gallery.data.model.PhotoItem

/** Active date label for the top-center indicator (spec: top date indicator). */
object DateIndicator {
    /**
     * Section of the entry at the vertical center of the viewport, as in the
     * Flutter PhotoGrid._onScroll logic. Returns null for an empty layout.
     */
    fun activeSectionIndex(
        layout: GridLayout,
        scrollOffsetDp: Float,
        viewportHeightDp: Float,
    ): Int? {
        if (layout.entries.isEmpty()) return null
        val target = scrollOffsetDp + if (viewportHeightDp > 0f) viewportHeightDp / 2f else 0f
        return layout.entries.lastIndexAtOrBefore(target).let { layout.entries[it].sectionIndex }
    }

    fun activeLabel(
        layout: GridLayout,
        sections: List<DateSection>,
        scrollOffsetDp: Float,
        viewportHeightDp: Float,
    ): String? {
        val index = activeSectionIndex(layout, scrollOffsetDp, viewportHeightDp) ?: return null
        return sections.getOrNull(index)?.header
    }
}

data class ZoomAnchor(val path: String, val fraction: Float)

data class ScrollTarget(val entryIndex: Int, val offsetDp: Float)

/**
 * Keeps the same region visible when the zoom level changes, as in the
 * Flutter PhotoGrid._captureAnchor / _restoreAnchor logic.
 */
object GridAnchor {
    /** First visible entry at [scrollOffsetDp], anchored to its first photo. */
    fun capture(
        layout: GridLayout,
        sections: List<DateSection>,
        scrollOffsetDp: Float,
    ): ZoomAnchor? {
        if (sections.isEmpty() || layout.entries.isEmpty()) return null
        val offset = scrollOffsetDp + 8f
        val index = layout.entries.lastIndexAtOrBefore(offset)
        if (index < 0) return null
        val entry = layout.entries[index]
        val section = sections.getOrNull(entry.sectionIndex) ?: return null
        if (section.photos.isEmpty()) return null
        val path = if (entry.rowIndex >= 0) {
            layout.rowsBySection.getOrNull(entry.sectionIndex)
                ?.getOrNull(entry.rowIndex)
                ?.items?.firstOrNull()?.photo?.path
                ?: section.photos.first().path
        } else {
            section.photos.first().path
        }
        val fraction = if (entry.heightDp <= 0f) {
            0f
        } else {
            ((offset - entry.startDp) / entry.heightDp).coerceIn(0f, 1f)
        }
        return ZoomAnchor(path, fraction)
    }

    /** Scroll offset for the anchored photo in a new layout, or null if gone. */
    fun restoreOffset(
        layout: GridLayout,
        sections: List<DateSection>,
        anchor: ZoomAnchor,
    ): Float? {
        for (sectionIndex in sections.indices) {
            val rows = layout.rowsBySection.getOrNull(sectionIndex) ?: continue
            var rowOffset = layout.sectionStartsDp.getOrElse(sectionIndex) { 0f } +
                JustifiedLayout.HEADER_HEIGHT_DP
            for (row in rows) {
                for (item in row.items) {
                    if (item.photo.path == anchor.path) {
                        return rowOffset + anchor.fraction * row.heightDp
                    }
                }
                rowOffset += row.heightDp + JustifiedLayout.SPACING_DP
            }
        }
        return null
    }

    /** Lazy list entry and offset to scroll to for the anchored photo. */
    fun restoreTarget(
        layout: GridLayout,
        sections: List<DateSection>,
        anchor: ZoomAnchor,
    ): ScrollTarget? {
        val offset = restoreOffset(layout, sections, anchor) ?: return null
        if (layout.entries.isEmpty()) return null
        val index = layout.entries.lastIndexAtOrBefore(offset)
        val entry = layout.entries[index]
        return ScrollTarget(index, (offset - entry.startDp).coerceAtLeast(0f))
    }
}

/**
 * Bounded thumbnail requests. Only photos in the visible entry range plus a
 * cache margin are requested, so an 18,000-item library never asks for all
 * thumbnails at once.
 */
object VisibleItemsPlanner {
    const val DEFAULT_CACHE_EXTENT_DP = 800f

    fun visibleEntryRange(
        layout: GridLayout,
        scrollOffsetDp: Float,
        viewportHeightDp: Float,
        cacheExtentDp: Float = DEFAULT_CACHE_EXTENT_DP,
    ): IntRange {
        if (layout.entries.isEmpty()) return IntRange.EMPTY
        val top = scrollOffsetDp - cacheExtentDp
        val bottom = scrollOffsetDp + viewportHeightDp + cacheExtentDp
        if (bottom < layout.entries.first().startDp) return IntRange.EMPTY
        var first = layout.entries.lastIndexAtOrBefore(top)
        if (layout.entries[first].startDp + layout.entries[first].heightDp < top) first++
        if (first >= layout.entries.size) return IntRange.EMPTY
        val last = layout.entries.lastIndexAtOrBefore(bottom)
        if (last < first) return IntRange.EMPTY
        return first..last
    }

    fun photosForEntries(
        layout: GridLayout,
        sections: List<DateSection>,
        firstEntry: Int,
        lastEntry: Int,
    ): List<PhotoItem> {
        if (layout.entries.isEmpty() || firstEntry > lastEntry) return emptyList()
        val from = firstEntry.coerceAtLeast(0)
        val to = lastEntry.coerceAtMost(layout.entries.size - 1)
        if (from > to) return emptyList()
        val out = mutableListOf<PhotoItem>()
        for (i in from..to) {
            val entry = layout.entries[i]
            if (entry.rowIndex < 0) continue
            val row = layout.rowsBySection.getOrNull(entry.sectionIndex)
                ?.getOrNull(entry.rowIndex) ?: continue
            for (item in row.items) out.add(item.photo)
        }
        return out
    }

    fun visiblePhotos(
        layout: GridLayout,
        sections: List<DateSection>,
        scrollOffsetDp: Float,
        viewportHeightDp: Float,
        cacheExtentDp: Float = DEFAULT_CACHE_EXTENT_DP,
    ): List<PhotoItem> {
        val range = visibleEntryRange(layout, scrollOffsetDp, viewportHeightDp, cacheExtentDp)
        if (range.isEmpty()) return emptyList()
        return photosForEntries(layout, sections, range.first, range.last)
    }
}

internal fun List<TimelineEntry>.lastIndexAtOrBefore(offsetDp: Float): Int {
    var lo = 0
    var hi = size - 1
    var index = 0
    while (lo <= hi) {
        val mid = (lo + hi) ushr 1
        if (this[mid].startDp <= offsetDp) {
            index = mid
            lo = mid + 1
        } else {
            hi = mid - 1
        }
    }
    return index
}
