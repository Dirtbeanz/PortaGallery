package com.photoalbum.photo_gallery.data

import android.content.Context
import org.json.JSONObject
import java.io.File
import java.nio.file.Files
import java.nio.file.StandardCopyOption

data class AppConfig(
    val libraryPath: String? = null,
    val showHiddenFolders: Boolean = false,
)

/** Reads and writes the same config.json shape as the Flutter app. */
class ConfigStore(context: Context) {
    private val configFile = File(context.filesDir, "config.json")

    fun load(): AppConfig {
        return try {
            if (!configFile.exists()) return AppConfig()
            val json = JSONObject(configFile.readText())
            val path = if (json.isNull("libraryPath")) {
                null
            } else {
                json.optString("libraryPath").takeIf { it.isNotBlank() }
            }
            AppConfig(
                libraryPath = path,
                showHiddenFolders = json.optBoolean("showHiddenFolders", false),
            )
        } catch (_: Throwable) {
            AppConfig()
        }
    }

    @Synchronized
    fun save(config: AppConfig) {
        val parent = configFile.parentFile ?: return
        if (!parent.exists()) parent.mkdirs()
        val temp = File(parent, "config.json.tmp")
        val json = JSONObject()
            .put("libraryPath", config.libraryPath ?: JSONObject.NULL)
            .put("showHiddenFolders", config.showHiddenFolders)
        temp.writeText(json.toString())
        try {
            Files.move(
                temp.toPath(),
                configFile.toPath(),
                StandardCopyOption.REPLACE_EXISTING,
                StandardCopyOption.ATOMIC_MOVE,
            )
        } catch (_: Throwable) {
            try {
                Files.move(
                    temp.toPath(),
                    configFile.toPath(),
                    StandardCopyOption.REPLACE_EXISTING,
                )
            } catch (_: Throwable) {
                temp.delete()
                throw IllegalStateException("Could not save config")
            }
        }
    }
}
