package com.photoalbum.photo_gallery.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.requiredSize
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Favorite
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.outlined.Image
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import coil.compose.AsyncImage
import com.photoalbum.photo_gallery.data.Photo
import java.io.File

private data class GridItem(
    val photo: Photo,
    val widthPx: Float,
    val index: Int,
)

@Composable
fun JustifiedPhotoGrid(
    photos: List<Photo>,
    viewModel: GalleryViewModel,
    modifier: Modifier = Modifier,
    onPhotoClick: (Photo, Int) -> Unit = { _, _ -> },
) {
    BoxWithConstraints(modifier.fillMaxSize()) {
        val density = LocalDensity.current
        val rowHeight = 120.dp
        val spacingPx = with(density) { 2.dp.toPx() }
        val horizontalPaddingPx = with(density) { 2.dp.toPx() }
        val rowHeightPx = with(density) { rowHeight.toPx() }
        val availableWidthPx =
            (constraints.maxWidth.toFloat() - horizontalPaddingPx * 2f).coerceAtLeast(1f)
        val rows = remember(photos, availableWidthPx, rowHeightPx, spacingPx) {
            buildRows(photos, availableWidthPx, rowHeightPx, spacingPx)
        }

        LazyColumn(
            modifier = Modifier.fillMaxSize(),
            contentPadding = PaddingValues(horizontal = 2.dp, vertical = 2.dp),
            verticalArrangement = Arrangement.spacedBy(2.dp),
        ) {
            items(
                items = rows,
                key = { row -> row.first().photo.path },
            ) { row ->
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(2.dp),
                ) {
                    for (item in row) {
                        PhotoTile(
                            photo = item.photo,
                            width = with(density) { item.widthPx.toDp() },
                            height = rowHeight,
                            viewModel = viewModel,
                            onClick = { onPhotoClick(item.photo, item.index) },
                        )
                    }
                }
            }
        }
    }
}

private fun buildRows(
    photos: List<Photo>,
    availableWidth: Float,
    rowHeight: Float,
    spacing: Float,
): List<List<GridItem>> {
    val rows = ArrayList<List<GridItem>>()
    var current = ArrayList<GridItem>()
    var currentWidth = 0f

    for ((index, photo) in photos.withIndex()) {
        val rawRatio = photo.aspectRatio
        val baseRatio = if (rawRatio.isFinite() && rawRatio > 0.05) rawRatio else 1.0
        val ratio = if (photo.rotation % 2 == 1) 1.0 / baseRatio else baseRatio
        val itemWidth =
            (rowHeight * ratio).toFloat().coerceIn(1f, availableWidth)
        val gap = if (current.isEmpty()) 0f else spacing
        if (current.isNotEmpty() && currentWidth + gap + itemWidth > availableWidth + 0.5f) {
            rows.add(current)
            current = ArrayList()
            currentWidth = 0f
        }
        currentWidth += (if (current.isEmpty()) 0f else spacing) + itemWidth
        current.add(GridItem(photo = photo, widthPx = itemWidth, index = index))
    }
    if (current.isNotEmpty()) rows.add(current)
    return rows
}

@Composable
private fun PhotoTile(
    photo: Photo,
    width: Dp,
    height: Dp,
    viewModel: GalleryViewModel,
    onClick: () -> Unit,
) {
    val key = "${photo.path}|${photo.sizeBytes}|${photo.modifiedAt}"
    val thumbnail by produceState<File?>(
        initialValue = null,
        key1 = key,
    ) {
        value = viewModel.thumbnail(photo)
    }

    Box(
        modifier = Modifier
            .size(width = width, height = height)
            .clip(RoundedCornerShape(4.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant)
            .clickable(onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        val file = thumbnail
        val turns = ((photo.rotation % 4) + 4) % 4
        if (file != null) {
            val imageModifier = if (turns % 2 == 1) {
                Modifier.requiredSize(width = height, height = width)
            } else {
                Modifier.fillMaxSize()
            }
            AsyncImage(
                model = file,
                contentDescription = photo.name,
                contentScale = ContentScale.Fit,
                modifier = imageModifier.graphicsLayer {
                    rotationZ = turns * 90f
                },
            )
        } else {
            Icon(
                imageVector = Icons.Outlined.Image,
                contentDescription = null,
                tint = MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.7f),
                modifier = Modifier.size(28.dp),
            )
        }

        if (photo.isFavorite) {
            Box(
                modifier = Modifier
                    .align(Alignment.TopEnd)
                    .padding(4.dp)
                    .clip(RoundedCornerShape(3.dp))
                    .background(Color.Black.copy(alpha = 0.55f))
                    .padding(3.dp),
            ) {
                Icon(
                    imageVector = Icons.Default.Favorite,
                    contentDescription = "Favorite",
                    tint = Color(0xFFFF5252),
                    modifier = Modifier.size(14.dp),
                )
            }
        }

        if (photo.isVideo) {
            Row(
                modifier = Modifier
                    .align(Alignment.BottomStart)
                    .padding(4.dp)
                    .clip(RoundedCornerShape(3.dp))
                    .background(Color.Black.copy(alpha = 0.65f))
                    .padding(horizontal = 4.dp, vertical = 2.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Icon(
                    imageVector = Icons.Default.PlayArrow,
                    contentDescription = null,
                    tint = Color.White,
                    modifier = Modifier.size(12.dp),
                )
                Spacer(Modifier.width(1.dp))
                Text(
                    text = "VIDEO",
                    color = Color.White,
                    fontSize = 9.sp,
                    fontWeight = FontWeight.SemiBold,
                )
            }
        }
    }
}
