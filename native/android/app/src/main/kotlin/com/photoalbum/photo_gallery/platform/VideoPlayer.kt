package com.photoalbum.photo_gallery.platform

import android.net.Uri
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.viewinterop.AndroidView
import androidx.media3.common.MediaItem
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.ui.PlayerView
import java.io.File

/** Plays a local video file with Media3 ExoPlayer. */
@Composable
fun VideoPlayerView(path: String, modifier: Modifier = Modifier) {
    val context = LocalContext.current
    val player = remember(path) {
        try {
            ExoPlayer.Builder(context).build().apply {
                setMediaItem(MediaItem.fromUri(Uri.fromFile(File(path))))
                prepare()
                playWhenReady = true
            }
        } catch (_: Exception) {
            null
        }
    }
    DisposableEffect(player) {
        onDispose {
            try {
                player?.release()
            } catch (_: Exception) {
            }
        }
    }
    if (player == null) {
        Box(modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
            Text("Cannot play this video", color = Color.White)
        }
        return
    }
    AndroidView(
        factory = { ctx ->
            PlayerView(ctx).apply {
                this.player = player
                useController = true
            }
        },
        modifier = modifier.fillMaxSize(),
    )
}
