package com.photoalbum.photo_gallery.ui

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import com.photoalbum.photo_gallery.ui.library.Album

internal object ImportTestTags {
    const val DIALOG = "import-dialog"
    const val ROOT = "import-root"
    const val ALBUM = "import-album"
    const val NEW = "import-new"
    const val INPUT = "import-name-input"
    const val CONFIRM = "import-confirm"
    const val CANCEL = "import-cancel"
}

/** Chooses the album folder for imported files. Null subfolder means the library root. */
@Composable
internal fun ImportDialog(
    albums: List<Album>,
    onPick: (String?) -> Unit,
    onDismiss: () -> Unit,
) {
    var newAlbum by remember { mutableStateOf(false) }
    var name by remember { mutableStateOf("") }

    AlertDialog(
        modifier = Modifier.testTag(ImportTestTags.DIALOG),
        onDismissRequest = onDismiss,
        title = { Text(if (newAlbum) "New album" else "Import to album") },
        text = {
            if (newAlbum) {
                OutlinedTextField(
                    value = name,
                    onValueChange = { name = it },
                    singleLine = true,
                    label = { Text("Album name") },
                    modifier = Modifier.testTag(ImportTestTags.INPUT),
                )
            } else {
                Column(
                    Modifier.heightIn(max = 300.dp).verticalScroll(rememberScrollState()),
                ) {
                    TextButton(
                        onClick = { onPick(null) },
                        modifier = Modifier.testTag(ImportTestTags.ROOT),
                    ) { Text("Default (root)") }
                    TextButton(
                        onClick = { newAlbum = true },
                        modifier = Modifier.testTag(ImportTestTags.NEW),
                    ) { Text("New album…") }
                    for (album in albums) {
                        if (album.path.isEmpty()) continue
                        TextButton(
                            onClick = { onPick(album.path) },
                            modifier = Modifier.testTag(ImportTestTags.ALBUM),
                        ) { Text(album.path) }
                    }
                }
            }
        },
        confirmButton = {
            if (newAlbum) {
                TextButton(
                    onClick = {
                        val clean = name.trim()
                        if (clean.isNotEmpty()) onPick(clean)
                    },
                    modifier = Modifier.testTag(ImportTestTags.CONFIRM),
                ) { Text("Create & Import") }
            }
        },
        dismissButton = {
            TextButton(
                onClick = onDismiss,
                modifier = Modifier.testTag(ImportTestTags.CANCEL),
            ) { Text("Cancel") }
        },
    )
}
