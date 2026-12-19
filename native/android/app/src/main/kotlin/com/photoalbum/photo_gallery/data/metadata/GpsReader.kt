package com.photoalbum.photo_gallery.data.metadata

import java.io.File

/** A photo location from EXIF GPS tags. */
data class GeoPoint(val lat: Double, val lon: Double)

/** Reads GPS coordinates for the map view. Spec: GPS from JPEG EXIF only. */
object GpsReader {
    private val EXTENSIONS = setOf("jpg", "jpeg", "jpe", "jfif", "tif", "tiff")

    fun isCandidate(path: String): Boolean =
        path.substringAfterLast('.', "").lowercase() in EXTENSIONS

    fun read(file: File): GeoPoint? {
        if (!file.isFile) return null
        val meta = try {
            ExifTags.read(file)
        } catch (_: Exception) {
            return null
        }
        val lat = meta.gpsLatitude ?: return null
        val lon = meta.gpsLongitude ?: return null
        if (lat !in -90.0..90.0 || lon !in -180.0..180.0 || (lat == 0.0 && lon == 0.0)) return null
        return GeoPoint(lat, lon)
    }
}
