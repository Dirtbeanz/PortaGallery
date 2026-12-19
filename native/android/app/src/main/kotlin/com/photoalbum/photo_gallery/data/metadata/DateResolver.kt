package com.photoalbum.photo_gallery.data.metadata

import java.io.File
import java.time.LocalDateTime

/** Picks the right capture-date reader for a file. Spec section 5. */
object DateResolver {
    fun resolveDateTaken(file: File, isVideo: Boolean): LocalDateTime? =
        if (isVideo) VideoDateReader.read(file) else ExifDates.read(file)
}
