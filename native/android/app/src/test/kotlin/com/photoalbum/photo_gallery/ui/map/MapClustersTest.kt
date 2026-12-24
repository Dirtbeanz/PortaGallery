package com.photoalbum.photo_gallery.ui.map

import com.photoalbum.photo_gallery.data.model.PhotoItem
import com.photoalbum.photo_gallery.ui.MapPhoto
import kotlin.math.abs
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class MapClustersTest {
    private fun photo(name: String) = PhotoItem(
        path = "/lib/$name",
        name = name,
        album = "",
        sizeBytes = 100,
        modifiedAtMs = 1_700_000_000_000L,
        isVideo = false,
        aspectRatio = 1.0,
    )

    private fun point(name: String, lat: Double, lon: Double) =
        MapPhoto(photo(name), lat, lon)

    @Test
    fun nearbyPhotosGroupAtLowZoom() {
        val points = listOf(
            point("a.jpg", 48.8566, 2.3522),
            point("b.jpg", 48.8666, 2.3522),
        )
        val clusters = MapClusters.build(points, GeoCoord(48.86, 2.35), 4.0, 800.0, 600.0)
        assertEquals(1, clusters.size)
        assertEquals(2, clusters.single().count)
        assertEquals(0, clusters.single().leaderIndex)
        assertTrue(abs(clusters.single().screen.x - 400.0) < 30.0)
    }

    @Test
    fun zoomingInSpreadsPhotos() {
        val points = listOf(
            point("a.jpg", 48.8566, 2.3522),
            point("b.jpg", 48.8566, 2.3622),
        )
        val clusters = MapClusters.build(points, GeoCoord(48.8566, 2.3572), 15.0, 800.0, 600.0)
        assertEquals(2, clusters.size)
        assertEquals(1, clusters[0].count)
        assertEquals(1, clusters[1].count)
        assertTrue(abs(clusters[0].screen.x - clusters[1].screen.x) > 56.0)
    }

    @Test
    fun sameSpotStaysGroupedAtMaxZoom() {
        val points = listOf(
            point("a.jpg", 10.0, 20.0),
            point("b.jpg", 10.0, 20.0),
            point("c.jpg", 10.0, 20.00001),
        )
        val clusters = MapClusters.build(points, GeoCoord(10.0, 20.0), 19.0, 800.0, 600.0)
        assertEquals(1, clusters.size)
        assertEquals(3, clusters.single().count)
    }

    @Test
    fun pointsOutsideViewAreSkipped() {
        val points = listOf(
            point("near.jpg", 48.8566, 2.3522),
            point("far.jpg", -33.8688, 151.2093),
        )
        val clusters = MapClusters.build(points, GeoCoord(48.8566, 2.3522), 8.0, 800.0, 600.0)
        assertEquals(1, clusters.size)
        assertEquals(0, clusters.single().leaderIndex)
    }

    @Test
    fun interleavedMergesKeepLeaderScreensAligned() {
        // Five far-apart groups. After photo 4 merges into cluster 0, cluster
        // and photo indices differ. Photo 6 merges into the last cluster.
        val points = listOf(
            point("a.jpg", 0.0, -1.6),
            point("b.jpg", 0.0, -1.2),
            point("c.jpg", 0.0, -0.8),
            point("d.jpg", 0.0, -0.4),
            point("e.jpg", 0.0, -1.6),
            point("f.jpg", 0.0, 0.4),
            point("g.jpg", 0.0, 0.42),
        )
        val clusters = MapClusters.build(points, GeoCoord(0.0, 0.0), 8.0, 800.0, 600.0)
        assertEquals(5, clusters.size)
        assertEquals(0, clusters[0].leaderIndex)
        assertEquals(listOf(0, 4), clusters[0].memberIndices)
        assertEquals(5, clusters[4].leaderIndex)
        assertEquals(listOf(5, 6), clusters[4].memberIndices)
        assertTrue(abs(clusters[4].screen.x - clusters[3].screen.x) > 56.0)
    }

    @Test
    fun firstPhotoLeadsCluster() {
        val points = listOf(
            point("a.jpg", 48.8566, 2.3522),
            point("b.jpg", 48.8567, 2.3523),
            point("c.jpg", 48.8566, 2.3522),
        )
        val clusters = MapClusters.build(points, GeoCoord(48.8566, 2.3522), 12.0, 800.0, 600.0)
        assertEquals(1, clusters.size)
        assertEquals(0, clusters.single().leaderIndex)
        assertEquals(listOf(0, 1, 2), clusters.single().memberIndices)
    }
}
