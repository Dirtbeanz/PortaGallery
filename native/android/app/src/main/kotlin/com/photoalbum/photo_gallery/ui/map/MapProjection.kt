package com.photoalbum.photo_gallery.ui.map

import kotlin.math.PI
import kotlin.math.atan
import kotlin.math.cos
import kotlin.math.floor
import kotlin.math.ln
import kotlin.math.pow
import kotlin.math.sinh
import kotlin.math.tan

data class GeoCoord(val lat: Double, val lon: Double)

/** Pixel position relative to the top-left corner of the map view. */
data class ScreenPoint(val x: Double, val y: Double)

data class MapTile(val zoom: Int, val x: Int, val y: Int)

/** Web Mercator projection for the online OSM tile map. Pure math, no Android types. */
object MapProjection {
    const val TILE_SIZE = 256.0
    const val MIN_ZOOM = 2.0
    const val MAX_ZOOM = 19.0
    private const val MAX_LAT = 85.05112878

    fun clampZoom(zoom: Double): Double = if (zoom.isNaN()) MIN_ZOOM else zoom.coerceIn(MIN_ZOOM, MAX_ZOOM)

    fun clampLat(lat: Double): Double = lat.coerceIn(-MAX_LAT, MAX_LAT)

    fun normalizeLon(lon: Double): Double {
        var l = lon
        while (l > 180.0) l -= 360.0
        while (l < -180.0) l += 360.0
        return l
    }

    fun worldSize(zoom: Double): Double = TILE_SIZE * 2.0.pow(zoom)

    /** Web Mercator world position in the unit square at any zoom. */
    fun projectNormalized(lat: Double, lon: Double): ScreenPoint {
        val x = (normalizeLon(lon) + 180.0) / 360.0
        val rad = Math.toRadians(clampLat(lat))
        val y = (1.0 - ln(tan(rad) + 1.0 / cos(rad)) / PI) / 2.0
        return ScreenPoint(x, y)
    }

    fun project(lat: Double, lon: Double, zoom: Double): ScreenPoint {
        val n = projectNormalized(lat, lon)
        val size = worldSize(zoom)
        return ScreenPoint(n.x * size, n.y * size)
    }

    fun unproject(point: ScreenPoint, zoom: Double): GeoCoord {
        val size = worldSize(zoom)
        val lon = point.x / size * 360.0 - 180.0
        val n = PI - 2.0 * PI * point.y / size
        val lat = Math.toDegrees(atan(sinh(n)))
        return GeoCoord(clampLat(lat), normalizeLon(lon))
    }

    /** Screen position of a geo point for the current center and view size. */
    fun toScreen(
        lat: Double,
        lon: Double,
        center: GeoCoord,
        zoom: Double,
        widthPx: Double,
        heightPx: Double,
    ): ScreenPoint {
        val z = clampZoom(zoom)
        val size = worldSize(z)
        val c = projectNormalized(center.lat, center.lon)
        val p = projectNormalized(lat, lon)
        return ScreenPoint(
            (p.x - c.x) * size + widthPx / 2.0,
            (p.y - c.y) * size + heightPx / 2.0,
        )
    }

    /** New center after dragging the map content by (dxPx, dyPx). */
    fun pan(center: GeoCoord, dxPx: Double, dyPx: Double, zoom: Double): GeoCoord {
        val z = clampZoom(zoom)
        val c = project(center.lat, center.lon, z)
        return unproject(ScreenPoint(c.x - dxPx, c.y - dyPx), z)
    }

    /** New center after zooming while keeping the anchor point fixed on screen. */
    fun zoomAround(
        center: GeoCoord,
        oldZoom: Double,
        newZoom: Double,
        anchorX: Double,
        anchorY: Double,
        widthPx: Double,
        heightPx: Double,
    ): GeoCoord {
        val oldZ = clampZoom(oldZoom)
        val newZ = clampZoom(newZoom)
        val c = project(center.lat, center.lon, oldZ)
        val topLeft = ScreenPoint(c.x - widthPx / 2.0, c.y - heightPx / 2.0)
        val anchor = unproject(ScreenPoint(topLeft.x + anchorX, topLeft.y + anchorY), oldZ)
        val p = project(anchor.lat, anchor.lon, newZ)
        return unproject(
            ScreenPoint(p.x - anchorX + widthPx / 2.0, p.y - anchorY + heightPx / 2.0),
            newZ,
        )
    }

    /** Tiles needed to fill the viewport at the current center and zoom. */
    fun visibleTiles(
        center: GeoCoord,
        zoom: Double,
        widthPx: Double,
        heightPx: Double,
    ): List<MapTile> {
        val z = clampZoom(zoom)
        val tileZoom = floor(z).toInt().coerceIn(0, 19)
        val tilePx = TILE_SIZE * 2.0.pow(z - tileZoom)
        val c = project(center.lat, center.lon, z)
        val left = c.x - widthPx / 2.0
        val top = c.y - heightPx / 2.0
        val count = 1 shl tileZoom
        val minX = floor(left / tilePx).toInt().coerceAtLeast(0)
        val maxX = floor((left + widthPx) / tilePx).toInt().coerceAtMost(count - 1)
        val minY = floor(top / tilePx).toInt().coerceAtLeast(0)
        val maxY = floor((top + heightPx) / tilePx).toInt().coerceAtMost(count - 1)
        if (minX > maxX || minY > maxY) return emptyList()
        val out = ArrayList<MapTile>()
        for (ty in minY..maxY) {
            for (tx in minX..maxX) {
                out.add(MapTile(tileZoom, tx, ty))
            }
        }
        return out
    }

    /** Top-left screen position and pixel size of a tile at the current view. */
    fun tileRect(
        tile: MapTile,
        center: GeoCoord,
        zoom: Double,
        widthPx: Double,
        heightPx: Double,
    ): Pair<ScreenPoint, Double> {
        val z = clampZoom(zoom)
        val tilePx = TILE_SIZE * 2.0.pow(z - tile.zoom)
        val c = project(center.lat, center.lon, z)
        val left = c.x - widthPx / 2.0
        val top = c.y - heightPx / 2.0
        return ScreenPoint(tile.x * tilePx - left, tile.y * tilePx - top) to tilePx
    }
}
