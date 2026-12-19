package com.photoalbum.photo_gallery.ui.map

import kotlin.math.abs
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class MapProjectionTest {
    @Test
    fun projectAndUnprojectRoundTrip() {
        val points = listOf(GeoCoord(48.8566, 2.3522), GeoCoord(-33.8688, 151.2093), GeoCoord(0.0, 0.0))
        for (p in points) {
            val projected = MapProjection.project(p.lat, p.lon, 10.0)
            val back = MapProjection.unproject(projected, 10.0)
            assertEquals(p.lat, back.lat, 1e-6)
            assertEquals(p.lon, back.lon, 1e-6)
        }
    }

    @Test
    fun worldIsSquareAndZoomDoublesSize() {
        assertEquals(256.0, MapProjection.worldSize(0.0), 1e-9)
        assertEquals(512.0, MapProjection.worldSize(1.0), 1e-9)
        val p = MapProjection.project(10.0, 20.0, 3.0)
        assertTrue(p.x in 0.0..MapProjection.worldSize(3.0))
        assertTrue(p.y in 0.0..MapProjection.worldSize(3.0))
    }

    @Test
    fun centerPointAppearsAtViewCenter() {
        val center = GeoCoord(20.0, 0.0)
        val s = MapProjection.toScreen(20.0, 0.0, center, 4.0, 300.0, 500.0)
        assertEquals(150.0, s.x, 1e-6)
        assertEquals(250.0, s.y, 1e-6)
    }

    @Test
    fun panMovesCenterOppositeToDrag() {
        val center = GeoCoord(20.0, 0.0)
        // Drag right: the map moves right, so the center moves west (smaller lon).
        val after = MapProjection.pan(center, 64.0, 0.0, 4.0)
        assertTrue(after.lon < center.lon)
        assertEquals(center.lat, after.lat, 1e-9)
        val down = MapProjection.pan(center, 0.0, 64.0, 4.0)
        assertTrue(down.lat > center.lat)
    }

    @Test
    fun zoomAroundKeepsAnchorGeoPointUnderAnchor() {
        val center = GeoCoord(48.0, 2.0)
        val width = 400.0
        val height = 600.0
        val anchorX = 120.0
        val anchorY = 200.0
        val before = MapProjection.unproject(
            ScreenPoint(
                MapProjection.project(center.lat, center.lon, 5.0).let { it.x - width / 2 + anchorX },
                MapProjection.project(center.lat, center.lon, 5.0).let { it.y - height / 2 + anchorY },
            ),
            5.0,
        )
        val newCenter = MapProjection.zoomAround(center, 5.0, 7.0, anchorX, anchorY, width, height)
        val after = MapProjection.unproject(
            ScreenPoint(
                MapProjection.project(newCenter.lat, newCenter.lon, 7.0).let { it.x - width / 2 + anchorX },
                MapProjection.project(newCenter.lat, newCenter.lon, 7.0).let { it.y - height / 2 + anchorY },
            ),
            7.0,
        )
        assertEquals(before.lat, after.lat, 1e-6)
        assertEquals(before.lon, after.lon, 1e-6)
    }

    @Test
    fun visibleTilesCoverTheViewport() {
        val center = GeoCoord(48.8566, 2.3522)
        val tiles = MapProjection.visibleTiles(center, 4.0, 320.0, 480.0)
        assertTrue(tiles.isNotEmpty())
        assertTrue(tiles.all { it.zoom == 4 })
        val rect = MapProjection.tileRect(tiles.first(), center, 4.0, 320.0, 480.0)
        assertTrue(abs(rect.second - 256.0) < 1e-6)
        // Center tile is among the visible tiles at zoom 4.
        MapProjection.project(center.lat, center.lon, 4.0).let { p ->
            val tx = (p.x / 256.0).toInt()
            val ty = (p.y / 256.0).toInt()
            assertTrue(tiles.any { it.x == tx && it.y == ty })
        }
    }

    @Test
    fun zoomIsClamped() {
        assertEquals(2.0, MapProjection.clampZoom(-5.0), 0.0)
        assertEquals(19.0, MapProjection.clampZoom(99.0), 0.0)
    }
}
