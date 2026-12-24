#pragma once

#include <QString>

/**
 * Paths inside the app data folder. Must match the Flutter app.
 * See native/docs/native-spec.md, section 3.
 */
namespace AppPaths {

constexpr auto DataDirName = "com.photoalbum.photo_gallery";
constexpr auto ConfigFile = "config.json";
constexpr auto DatabaseFile = "photo_gallery.db";
constexpr auto NativeCacheFile = "native_cache.db";
constexpr auto ThumbnailsDir = "thumbnails";
constexpr int SchemaVersion = 9;

QString dataDir();
QString configFile();
QString databaseFile();
QString nativeCacheFile();
QString thumbnailsDir();

} // namespace AppPaths
