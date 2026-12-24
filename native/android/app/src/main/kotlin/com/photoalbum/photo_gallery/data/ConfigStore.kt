package com.photoalbum.photo_gallery.data

import java.io.File
import java.nio.file.AtomicMoveNotSupportedException
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.booleanOrNull
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.jsonPrimitive

/** Settings stored in config.json. Unknown keys in the file are kept. */
data class GalleryConfig(
    val libraryPath: String? = null,
    val showHiddenFolders: Boolean = false,
    val themeMode: String = "system",
    val accentColor: String = "blue",
    val albumLayout: String = "grid",
    val collectionLayout: String = "grid",
) {
    val hasLibrary: Boolean
        get() = !libraryPath.isNullOrBlank()

    val isConfigured: Boolean
        get() = hasLibrary && File(libraryPath!!).isDirectory
}

/** Reads and writes config.json, compatible with the Flutter app. */
class ConfigStore(private val file: File) {

    fun load(): GalleryConfig {
        val root = loadObject()
        val libraryPath = (root["libraryPath"] as? JsonPrimitive)?.contentOrNull
        val showHidden = (root["showHiddenFolders"] as? JsonPrimitive)?.booleanOrNull ?: false
        val themeMode = (root["theme"] as? JsonPrimitive)?.contentOrNull?.takeIf { it.isNotBlank() } ?: "system"
        val accentColor = (root["accentColor"] as? JsonPrimitive)?.contentOrNull?.takeIf { it.isNotBlank() } ?: "blue"
        return GalleryConfig(
            libraryPath = libraryPath,
            showHiddenFolders = showHidden,
            themeMode = themeMode,
            accentColor = accentColor,
            albumLayout = layoutValue(root, "albumLayout", "grid"),
            collectionLayout = layoutValue(root, "collectionLayout", "grid"),
        )
    }

    fun saveLibraryPath(path: String) {
        val root = loadObject().toMutableMap()
        root["libraryPath"] = JsonPrimitive(path)
        writeObject(JsonObject(root))
    }

    fun saveShowHiddenFolders(value: Boolean) {
        val root = loadObject().toMutableMap()
        root["showHiddenFolders"] = JsonPrimitive(value)
        writeObject(JsonObject(root))
    }

    fun saveThemeMode(value: String) {
        val root = loadObject().toMutableMap()
        root["theme"] = JsonPrimitive(value)
        writeObject(JsonObject(root))
    }

    fun saveAccentColor(value: String) {
        val root = loadObject().toMutableMap()
        root["accentColor"] = JsonPrimitive(value)
        writeObject(JsonObject(root))
    }

    fun saveAlbumLayout(value: String) {
        val root = loadObject().toMutableMap()
        root["albumLayout"] = JsonPrimitive(if (value == "list") "list" else "grid")
        writeObject(JsonObject(root))
    }

    fun saveCollectionLayout(value: String) {
        val root = loadObject().toMutableMap()
        root["collectionLayout"] = JsonPrimitive(if (value == "list") "list" else "grid")
        writeObject(JsonObject(root))
    }

    private fun layoutValue(root: JsonObject, key: String, fallback: String): String {
        val value = (root[key] as? JsonPrimitive)?.contentOrNull
        return if (value == "list" || value == "grid") value else fallback
    }

    private fun loadObject(): JsonObject {
        if (!file.isFile) return JsonObject(emptyMap())
        return try {
            val element = Json.parseToJsonElement(file.readText())
            element as? JsonObject ?: JsonObject(emptyMap())
        } catch (_: Exception) {
            JsonObject(emptyMap())
        }
    }

    private fun writeObject(obj: JsonObject) {
        val parent = file.parentFile
        if (parent != null && !parent.isDirectory && !parent.mkdirs()) {
            throw IllegalStateException("Cannot create config folder: $parent")
        }
        val temp = File(parent, "${file.name}.tmp")
        try {
            temp.writeText(obj.toString())
            try {
                Files.move(
                    temp.toPath(),
                    file.toPath(),
                    StandardCopyOption.REPLACE_EXISTING,
                    StandardCopyOption.ATOMIC_MOVE,
                )
            } catch (_: AtomicMoveNotSupportedException) {
                Files.move(temp.toPath(), file.toPath(), StandardCopyOption.REPLACE_EXISTING)
            }
        } finally {
            if (temp.exists()) temp.delete()
        }
    }
}
