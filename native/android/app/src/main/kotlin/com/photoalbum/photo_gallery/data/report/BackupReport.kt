package com.photoalbum.photo_gallery.data.report

import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File
import java.time.Instant
import java.time.LocalDateTime
import java.time.ZoneId
import java.time.format.DateTimeFormatter

/** CSV backup report and library summary, same columns as the Flutter app. */
object BackupReport {
    const val HEADER = "path,name,album,type,size_bytes,date_modified"

    data class Summary(
        val total: Int,
        val photos: Int,
        val videos: Int,
        val totalBytes: Long,
        val albums: List<Pair<String, Int>>,
    )

    fun cell(value: String): String = "\"${value.replace("\"", "\"\"")}\""

    fun formatDate(ms: Long, zone: ZoneId = ZoneId.systemDefault()): String =
        LocalDateTime.ofInstant(Instant.ofEpochMilli(ms), zone)
            .format(DateTimeFormatter.ISO_LOCAL_DATE_TIME)

    fun csv(photos: List<PhotoItem>, zone: ZoneId = ZoneId.systemDefault()): String {
        val lines = ArrayList<String>(photos.size + 1)
        lines.add(HEADER)
        for (p in photos) {
            val album = p.album.ifEmpty { "Photos" }
            lines.add(
                listOf(
                    cell(p.path),
                    cell(p.name),
                    cell(album),
                    if (p.isVideo) "video" else "photo",
                    p.sizeBytes.toString(),
                    formatDate(p.modifiedAtMs, zone),
                ).joinToString(","),
            )
        }
        return lines.joinToString("\n")
    }

    fun summary(photos: List<PhotoItem>): Summary {
        val counts = HashMap<String, Int>()
        var videos = 0
        var totalBytes = 0L
        for (p in photos) {
            totalBytes += p.sizeBytes
            if (p.isVideo) videos++
            val album = p.album.ifEmpty { "Photos" }
            counts[album] = (counts[album] ?: 0) + 1
        }
        val albums = counts.entries
            .sortedWith(compareByDescending<Map.Entry<String, Int>> { it.value }.thenBy { it.key })
            .map { it.key to it.value }
        return Summary(
            total = photos.size,
            photos = photos.size - videos,
            videos = videos,
            totalBytes = totalBytes,
            albums = albums,
        )
    }

    fun write(photos: List<PhotoItem>, target: File, zone: ZoneId = ZoneId.systemDefault()): File {
        val parent = target.parentFile
        if (parent != null && !parent.isDirectory) parent.mkdirs()
        target.writeText(csv(photos, zone))
        return target
    }
}
