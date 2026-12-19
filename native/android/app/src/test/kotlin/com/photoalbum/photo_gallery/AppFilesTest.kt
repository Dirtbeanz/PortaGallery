package com.photoalbum.photo_gallery

import org.junit.Assert.assertEquals
import org.junit.Test

/** Toolchain smoke test. Spec rule tests land with milestone 1. */
class AppFilesTest {
    @Test
    fun namesMatchSharedSpec() {
        assertEquals("PortaGallery", AppFiles.APP_NAME)
        assertEquals("com.photoalbum.photo_gallery", AppFiles.DATA_DIR_NAME)
        assertEquals("config.json", AppFiles.CONFIG_FILE)
        assertEquals("photo_gallery.db", AppFiles.DATABASE_FILE)
        assertEquals("thumbnails", AppFiles.THUMBNAILS_DIR)
        assertEquals(9, AppFiles.SCHEMA_VERSION)
    }
}
