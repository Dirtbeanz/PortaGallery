package com.photoalbum.photo_gallery.ui

import android.Manifest
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.os.storage.StorageManager
import android.provider.Settings
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Folder
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File
import java.util.Locale

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun FolderPickerDialog(
    onDismiss: () -> Unit,
    onPick: (String) -> Unit,
) {
    val context = LocalContext.current
    var hasAccess by remember { mutableStateOf(hasStorageAccess(context)) }
    var roots by remember { mutableStateOf(listStorageRoots(context)) }
    var currentPath by remember { mutableStateOf<String?>(null) }
    var folders by remember { mutableStateOf<List<File>>(emptyList()) }
    var manualPath by remember { mutableStateOf("") }
    var error by remember { mutableStateOf<String?>(null) }

    val permissionLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) {
        hasAccess = hasStorageAccess(context)
        roots = listStorageRoots(context)
    }

    fun openFolder(rawPath: String) {
        val path = rawPath.trim()
        if (path.isEmpty()) return
        val directory = File(path)
        if (!directory.isDirectory) {
            error = "Folder does not exist or cannot be read: $path"
            return
        }
        error = null
        manualPath = directory.absolutePath
        currentPath = directory.absolutePath
        hasAccess = hasStorageAccess(context)
    }

    LaunchedEffect(currentPath) {
        val path = currentPath
        if (path == null) {
            folders = emptyList()
            return@LaunchedEffect
        }
        folders = withContext(Dispatchers.IO) {
            try {
                File(path).listFiles()
                    ?.filter { it.isDirectory && !it.name.startsWith(".") }
                    ?.sortedBy { it.name.lowercase(Locale.US) }
                    ?: emptyList()
            } catch (_: Throwable) {
                emptyList()
            }
        }
    }

    AlertDialog(
        onDismissRequest = onDismiss,
        title = {
            Text(if (currentPath == null) "Choose photo library" else "Choose folder")
        },
        text = {
            Column(modifier = Modifier.fillMaxWidth().heightIn(max = 440.dp)) {
                if (!hasAccess) {
                    Surface(
                        color = MaterialTheme.colorScheme.surfaceVariant,
                        shape = MaterialTheme.shapes.medium,
                        modifier = Modifier.fillMaxWidth().padding(bottom = 10.dp),
                    ) {
                        Column(modifier = Modifier.padding(12.dp)) {
                            Text(
                                "PortaGallery needs file access to read folders and USB drives. " +
                                    "After granting access, come back and tap Refresh or reopen this dialog.",
                                style = MaterialTheme.typography.bodySmall,
                            )
                            Spacer(Modifier.height(8.dp))
                            Button(
                                onClick = {
                                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                                        openAllFilesSettings(context)
                                    } else {
                                        permissionLauncher.launch(
                                            arrayOf(Manifest.permission.READ_EXTERNAL_STORAGE)
                                        )
                                    }
                                }
                            ) {
                                Text(
                                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                                        "Grant files access"
                                    } else {
                                        "Allow storage access"
                                    }
                                )
                            }
                        }
                    }
                }

                error?.let {
                    Text(
                        text = it,
                        color = MaterialTheme.colorScheme.error,
                        style = MaterialTheme.typography.bodySmall,
                        modifier = Modifier.padding(bottom = 8.dp),
                    )
                }

                val path = currentPath
                if (path == null) {
                    Text("Volumes", style = MaterialTheme.typography.titleSmall)
                    Spacer(Modifier.height(4.dp))
                    if (roots.isEmpty()) {
                        Text(
                            "No readable volumes found. Connect a drive or enter a path below.",
                            style = MaterialTheme.typography.bodySmall,
                            modifier = Modifier.padding(vertical = 12.dp),
                        )
                    } else {
                        LazyColumn(modifier = Modifier.heightIn(max = 200.dp)) {
                            items(roots) { root ->
                                ListItem(
                                    leadingContent = {
                                        Icon(Icons.Outlined.Folder, contentDescription = null)
                                    },
                                    headlineContent = { Text(root.second) },
                                    supportingContent = {
                                        Text(root.first, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                    },
                                    modifier = Modifier.clickable { openFolder(root.first) },
                                )
                            }
                        }
                    }

                    Spacer(Modifier.height(8.dp))
                    OutlinedTextField(
                        value = manualPath,
                        onValueChange = { manualPath = it },
                        label = { Text("Or enter a folder path") },
                        singleLine = true,
                        modifier = Modifier.fillMaxWidth(),
                    )
                    Spacer(Modifier.height(4.dp))
                    TextButton(onClick = { openFolder(manualPath) }) {
                        Text("Open path")
                    }
                } else {
                    Text(
                        text = path,
                        style = MaterialTheme.typography.bodySmall,
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Spacer(Modifier.height(4.dp))
                    Row {
                        TextButton(
                            onClick = {
                                val parent = File(path).parentFile
                                if (parent != null) openFolder(parent.absolutePath)
                            }
                        ) {
                            Text("Up")
                        }
                        TextButton(onClick = { currentPath = null }) {
                            Text("Volumes")
                        }
                        TextButton(
                            onClick = {
                                hasAccess = hasStorageAccess(context)
                                roots = listStorageRoots(context)
                                error = null
                            }
                        ) {
                            Text("Refresh")
                        }
                    }
                    if (folders.isEmpty()) {
                        Text(
                            "No subfolders",
                            style = MaterialTheme.typography.bodySmall,
                            modifier = Modifier.padding(vertical = 16.dp),
                        )
                    } else {
                        LazyColumn(modifier = Modifier.heightIn(max = 240.dp)) {
                            items(folders) { folder ->
                                ListItem(
                                    leadingContent = {
                                        Icon(Icons.Outlined.Folder, contentDescription = null)
                                    },
                                    headlineContent = {
                                        Text(
                                            folder.name,
                                            maxLines = 1,
                                            overflow = TextOverflow.Ellipsis,
                                        )
                                    },
                                    modifier = Modifier.clickable {
                                        openFolder(folder.absolutePath)
                                    },
                                )
                            }
                        }
                    }
                }
            }
        },
        confirmButton = {
            val path = currentPath
            if (path != null) {
                Button(onClick = { onPick(path) }) {
                    Text("Use this folder")
                }
            }
        },
        dismissButton = {
            Row {
                if (currentPath == null) {
                    TextButton(
                        onClick = {
                            hasAccess = hasStorageAccess(context)
                            roots = listStorageRoots(context)
                            error = null
                        }
                    ) {
                        Text("Refresh")
                    }
                }
                TextButton(onClick = onDismiss) {
                    Text("Cancel")
                }
            }
        },
    )
}

private fun hasStorageAccess(context: Context): Boolean {
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
        return try {
            Environment.isExternalStorageManager()
        } catch (_: Throwable) {
            false
        }
    }
    return ContextCompat.checkSelfPermission(
        context,
        Manifest.permission.READ_EXTERNAL_STORAGE,
    ) == PackageManager.PERMISSION_GRANTED
}

private fun openAllFilesSettings(context: Context) {
    try {
        context.startActivity(
            Intent(
                Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                Uri.parse("package:${context.packageName}"),
            )
        )
    } catch (_: Throwable) {
        try {
            context.startActivity(Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION))
        } catch (_: Throwable) {
        }
    }
}

private fun listStorageRoots(context: Context): List<Pair<String, String>> {
    val paths = linkedSetOf<String>()
    paths.add("/storage/emulated/0")
    paths.add("/storage")
    try {
        val manager = context.getSystemService(Context.STORAGE_SERVICE) as? StorageManager
        manager?.storageVolumes?.forEach { volume ->
            try {
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                    val dir = volume.directory?.absolutePath
                    if (!dir.isNullOrBlank() && dir != "/storage/emulated") {
                        paths.add(dir)
                    }
                } else {
                    val uuid = volume.uuid
                    if (!uuid.isNullOrBlank() && uuid != "emulated") {
                        val dir = "/storage/$uuid"
                        if (File(dir).isDirectory) paths.add(dir)
                    }
                }
            } catch (_: Throwable) {
            }
        }
    } catch (_: Throwable) {
    }

    return paths
        .filter { File(it).isDirectory }
        .map { path ->
            val label = when (path) {
                "/storage/emulated/0" -> "Internal storage"
                "/storage" -> "All storage"
                else -> path
            }
            path to label
        }
}
