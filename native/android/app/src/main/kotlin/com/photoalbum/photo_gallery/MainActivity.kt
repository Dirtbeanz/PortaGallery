package com.photoalbum.photo_gallery

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.Surface
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.ui.Modifier
import androidx.lifecycle.viewmodel.compose.viewModel
import com.photoalbum.photo_gallery.ui.GalleryScreen
import com.photoalbum.photo_gallery.ui.GalleryViewModel
import com.photoalbum.photo_gallery.ui.PortaGalleryTheme

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            val viewModel: GalleryViewModel = viewModel()
            val state by viewModel.state.collectAsState()
            PortaGalleryTheme(themeMode = state.themeMode, accent = state.accentColor) {
                Surface(modifier = Modifier.fillMaxSize()) {
                    GalleryScreen(viewModel = viewModel)
                }
            }
        }
    }
}
