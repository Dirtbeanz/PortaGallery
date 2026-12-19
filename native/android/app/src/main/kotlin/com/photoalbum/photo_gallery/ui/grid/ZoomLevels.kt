package com.photoalbum.photo_gallery.ui.grid

/** Four zoom levels and their row heights, matching the Flutter app. */
object ZoomLevels {
    const val MIN = 0
    const val MAX = 3
    const val DEFAULT = 1

    private val BASE_HEIGHTS = floatArrayOf(56f, 72f, 112f, 170f)

    fun clamp(level: Int): Int = level.coerceIn(MIN, MAX)

    fun rowHeightDp(level: Int, screenWidthDp: Float): Float {
        val base = BASE_HEIGHTS[clamp(level)]
        return when {
            screenWidthDp < 600f -> base * 0.7f
            screenWidthDp < 900f -> base * 0.85f
            else -> base
        }
    }
}
