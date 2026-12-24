package com.photoalbum.photo_gallery.ui.map

import com.photoalbum.photo_gallery.ui.MapPhoto
import kotlin.math.floor

/** Nearby photos that share one map marker. The first photo is the leader. */
data class MapCluster(
    val leaderIndex: Int,
    val memberIndices: List<Int>,
    val screen: ScreenPoint,
) {
    val count: Int get() = memberIndices.size
}

/**
 * Groups map photos by screen distance, matching the Linux MapClusters.
 * A fixed pixel radius spreads clusters into single thumbnails as the map
 * zooms in. Photos at one spot stay grouped at every zoom level.
 */
object MapClusters {
    const val RADIUS_PX = 56.0
    const val MARGIN_PX = 64.0

    fun build(
        points: List<MapPhoto>,
        center: GeoCoord,
        zoom: Double,
        widthPx: Double,
        heightPx: Double,
        radiusPx: Double = RADIUS_PX,
        marginPx: Double = MARGIN_PX,
    ): List<MapCluster> {
        if (points.isEmpty()) return emptyList()
        val radius = radiusPx.coerceAtLeast(1.0)
        val radiusSq = radius * radius
        val z = MapProjection.clampZoom(zoom)
        val world = MapProjection.worldSize(z)
        val centerNorm = MapProjection.projectNormalized(center.lat, center.lon)
        val halfWidth = widthPx / 2.0
        val halfHeight = heightPx / 2.0
        val buckets = HashMap<Long, MutableList<Int>>()
        // Indexed by cluster index (not by photo index).
        val leaderScreens = ArrayList<ScreenPoint>()
        val members = ArrayList<MutableList<Int>>()

        fun cellKey(cx: Int, cy: Int): Long =
            (cx.toLong() shl 32) xor (cy.toLong() and 0xffffffffL)

        for ((index, point) in points.withIndex()) {
            val s = ScreenPoint(
                (point.norm.x - centerNorm.x) * world + halfWidth,
                (point.norm.y - centerNorm.y) * world + halfHeight,
            )
            if (s.x < -marginPx || s.x > widthPx + marginPx ||
                s.y < -marginPx || s.y > heightPx + marginPx
            ) {
                continue
            }
            val cx = floor(s.x / radius).toInt()
            val cy = floor(s.y / radius).toInt()
            var best = -1
            var bestDist = radiusSq
            for (dy in -1..1) {
                for (dx in -1..1) {
                    val candidates = buckets[cellKey(cx + dx, cy + dy)] ?: continue
                    for (ci in candidates) {
                        val lead = leaderScreens[ci]
                        val ddx = lead.x - s.x
                        val ddy = lead.y - s.y
                        val d2 = ddx * ddx + ddy * ddy
                        if (d2 <= bestDist) {
                            bestDist = d2
                            best = ci
                        }
                    }
                }
            }
            if (best >= 0) {
                members[best].add(index)
                continue
            }
            val ci = members.size
            members.add(mutableListOf(index))
            leaderScreens.add(s)
            buckets.getOrPut(cellKey(cx, cy)) { mutableListOf() }.add(ci)
        }
        return members.mapIndexed { ci, list ->
            MapCluster(list[0], list.toList(), leaderScreens[ci])
        }
    }
}
