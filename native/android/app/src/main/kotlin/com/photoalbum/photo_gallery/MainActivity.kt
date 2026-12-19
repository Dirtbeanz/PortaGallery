package com.photoalbum.photo_gallery

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.Surface
import androidx.compose.ui.Modifier
import com.photoalbum.photo_gallery.ui.GalleryScreen
import com.photoalbum.photo_gallery.ui.PortaGalleryTheme

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            PortaGalleryTheme {
                Surface(modifier = Modifier.fillMaxSize()) {
                    GalleryScreen()
                }
            }
        }
    }
}
