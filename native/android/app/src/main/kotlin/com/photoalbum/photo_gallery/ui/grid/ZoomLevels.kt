package com.photoalbum.photo_gallery.ui.grid

/**
 * Five zoom levels and their row heights, matching the Linux and Flutter apps.
 * Level 2 keeps the old default size; level 0 adds a wider overview and
 * level 4 is a larger close-up.
 */
object ZoomLevels {
    const val MIN = 0
    const val MAX = 4
    const val DEFAULT = 2

    private val BASE_HEIGHTS = floatArrayOf(30f, 48f, 72f, 116f, 200f)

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
