package com.photoalbum.photo_gallery.platform

import android.graphics.BitmapFactory
import android.util.LruCache
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import java.net.HttpURLConnection
import java.net.URL
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/** Loads OpenStreetMap raster tiles for the map view. */
object AndroidOsmTiles {
    private const val TEMPLATE = "https://tile.openstreetmap.org/%d/%d/%d.png"
    private const val USER_AGENT = "PortaGallery/2.0 (com.photoalbum.photo_gallery)"
    private const val MAX_CACHED_TILES = 64
    private val memoryCache = object : LruCache<String, ImageBitmap>(MAX_CACHED_TILES) {}

    suspend fun fetchTile(z: Int, x: Int, y: Int): ImageBitmap? {
        val key = "$z/$x/$y"
        memoryCache.get(key)?.let { return it }
        val bitmap = withContext(Dispatchers.IO) {
            var connection: HttpURLConnection? = null
            try {
                val url = URL(String.format(TEMPLATE, z, x, y))
                connection = (url.openConnection() as HttpURLConnection).apply {
                    connectTimeout = 8000
                    readTimeout = 8000
                    setRequestProperty("User-Agent", USER_AGENT)
                }
                if (connection.responseCode != 200) return@withContext null
                connection.inputStream.use { input ->
                    val bytes = input.readBytes()
                    if (bytes.isEmpty()) return@withContext null
                    BitmapFactory.decodeByteArray(bytes, 0, bytes.size)?.asImageBitmap()
                }
            } catch (_: Exception) {
                null
            } finally {
                try {
                    connection?.disconnect()
                } catch (_: Exception) {
                }
            }
        }
        if (bitmap != null) memoryCache.put(key, bitmap)
        return bitmap
    }
}
