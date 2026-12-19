package com.photoalbum.photo_gallery.ui.viewer

import com.photoalbum.photo_gallery.data.db.PhotoNote
import com.photoalbum.photo_gallery.data.metadata.PhotoMetadata
import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.time.Instant
import java.time.LocalDateTime
import java.time.ZoneId
import java.time.ZoneOffset
import java.time.format.DateTimeFormatter
import java.util.Locale

/** Previous and next photos to preload in the viewer. */
object NeighborPlanner {
    fun preloadTargets(index: Int, count: Int): List<Int> {
        if (count <= 0 || index !in 0 until count) return emptyList()
        return listOfNotNull(
            (index - 1).takeIf { it in 0 until count },
            (index + 1).takeIf { it in 0 until count },
        )
    }
}

object ViewerRotation {
    fun normalize(turns: Int): Int = Math.floorMod(turns, 4)

    /** Add [delta] quarter turns (-1 left, +1 right), wrapped to 0..3. */
    fun step(turns: Int, delta: Int): Int = normalize(turns + delta)

    /** Aspect ratio after a quarter-turn override. */
    fun displayRatio(ratio: Double, turns: Int): Double {
        val safe = if (ratio.isFinite() && ratio > 0.0) ratio else 1.0
        return if (normalize(turns) % 2 == 1) 1.0 / safe else safe
    }
}

data class ZoomState(
    val scale: Float = 1f,
    val offsetX: Float = 0f,
    val offsetY: Float = 0f,
)

/** Pinch zoom and pan limits for the viewer. */
object ViewerZoom {
    const val MIN_SCALE = 1f
    const val MAX_SCALE = 5f

    fun clampScale(scale: Float): Float =
        if (!scale.isFinite()) MIN_SCALE else scale.coerceIn(MIN_SCALE, MAX_SCALE)

    fun transform(
        current: ZoomState,
        zoomChange: Float,
        panX: Float,
        panY: Float,
        width: Float,
        height: Float,
    ): ZoomState {
        val scale = clampScale(current.scale * zoomChange)
        val maxX = (width * (scale - 1f) / 2f).coerceAtLeast(0f)
        val maxY = (height * (scale - 1f) / 2f).coerceAtLeast(0f)
        return ZoomState(
            scale = scale,
            offsetX = (current.offsetX + panX).coerceIn(-maxX, maxX),
            offsetY = (current.offsetY + panY).coerceIn(-maxY, maxY),
        )
    }

    fun reset(): ZoomState = ZoomState()

    fun isZoomed(state: ZoomState): Boolean = state.scale > 1.01f
}

object ViewerIndex {
    /** Index to show after deleting the photo at [index]. Null closes the viewer. */
    fun afterDelete(index: Int, remaining: Int): Int? =
        if (remaining <= 0) null else index.coerceIn(0, remaining - 1)
}

/** Tag input parsing for the notes editor. */
object NotesEdit {
    fun parseTags(input: String): List<String> =
        input.split(',').map { it.trim() }.filter { it.isNotEmpty() }.distinct()
}

/** DatePicker uses UTC midnight; the app stores local start of day, like Flutter. */
object DateEdit {
    fun fromPickerMillis(utcMillis: Long, zone: ZoneId = ZoneId.systemDefault()): Long {
        val date = Instant.ofEpochMilli(utcMillis).atZone(ZoneOffset.UTC).toLocalDate()
        return date.atStartOfDay(zone).toInstant().toEpochMilli()
    }

    fun toPickerMillis(localMillis: Long, zone: ZoneId = ZoneId.systemDefault()): Long {
        val date = Instant.ofEpochMilli(localMillis).atZone(zone).toLocalDate()
        return date.atStartOfDay(ZoneOffset.UTC).toInstant().toEpochMilli()
    }
}

/** Info panel values. Matches the Flutter size label and date formats. */
object PhotoInfo {
    data class Row(val label: String, val value: String)

    private val DATE_TIME = DateTimeFormatter.ofPattern("uuuu-MM-dd HH:mm", Locale.US)

    fun sizeLabel(bytes: Long): String = when {
        bytes < 1024 -> "$bytes B"
        bytes < 1024 * 1024 -> String.format(Locale.US, "%.1f KB", bytes / 1024.0)
        bytes < 1024L * 1024 * 1024 -> String.format(Locale.US, "%.1f MB", bytes / (1024.0 * 1024.0))
        else -> String.format(Locale.US, "%.2f GB", bytes / (1024.0 * 1024.0 * 1024.0))
    }

    fun formatDateTime(ms: Long): String =
        DATE_TIME.format(Instant.ofEpochMilli(ms).atZone(ZoneId.systemDefault()))

    fun formatDateTime(date: LocalDateTime): String = DATE_TIME.format(date)

    fun rows(
        photo: PhotoItem,
        favorite: Boolean,
        meta: PhotoMetadata? = null,
        notes: PhotoNote? = null,
    ): List<Row> {
        val out = mutableListOf<Row>()
        out.add(Row("Name", photo.name))
        out.add(Row("Album", photo.album.ifEmpty { "Photos" }))
        out.add(Row("Type", if (photo.isVideo) "Video" else "Photo"))
        out.add(Row("Size", sizeLabel(photo.sizeBytes)))
        out.add(Row("Dimensions", meta?.dimensionsLabel ?: "Unknown"))
        val dateTaken = when {
            photo.dateTakenMs != null -> formatDateTime(photo.dateTakenMs)
            meta?.dateTaken != null -> formatDateTime(meta.dateTaken)
            else -> "Unknown"
        }
        out.add(Row("Date taken", dateTaken))
        out.add(Row("Modified", formatDateTime(photo.modifiedAtMs)))
        val camera = listOfNotNull(meta?.cameraMake, meta?.cameraModel)
            .filter { it.isNotBlank() }
            .joinToString(" ")
        if (camera.isNotEmpty()) out.add(Row("Camera", camera))
        meta?.iso?.let { out.add(Row("ISO", it)) }
        meta?.aperture?.let { out.add(Row("Aperture", it)) }
        meta?.shutterSpeed?.let { out.add(Row("Shutter", it)) }
        meta?.focalLength?.let { out.add(Row("Focal length", it)) }
        if (meta?.gpsLatitude != null && meta.gpsLongitude != null) {
            out.add(
                Row(
                    "Location",
                    String.format(Locale.US, "%.5f, %.5f", meta.gpsLatitude, meta.gpsLongitude),
                ),
            )
        }
        out.add(Row("Path", photo.path))
        if (notes != null) {
            if (notes.tags.isNotEmpty()) out.add(Row("Tags", notes.tags.joinToString(", ")))
            if (notes.comment.isNotBlank()) out.add(Row("Comment", notes.comment))
        }
        out.add(Row("Favorite", if (favorite) "Yes" else "No"))
        return out
    }
}
