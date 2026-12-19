#include "mediatypes.h"

#include <QFileInfo>

namespace MediaTypes {

const QSet<QString> &rawExtensions()
{
    static const QSet<QString> set = {
        ".raw", ".dng", ".cr2", ".cr3", ".crw", ".nef", ".nrw", ".arw",
        ".srf", ".sr2", ".orf", ".rw2", ".pef", ".raf", ".3fr", ".fff",
        ".mef", ".mos", ".mrw", ".x3f", ".erf", ".rwl", ".kdc", ".dcr",
        ".ari", ".srw", ".iiq", ".r3d", ".ptx", ".cap", ".rwz",
    };
    return set;
}

const QSet<QString> &imageExtensions()
{
    static const QSet<QString> set = [] {
        QSet<QString> s = {
            ".jpg", ".jpeg", ".jpe", ".png", ".gif", ".bmp", ".webp",
            ".heic", ".heif", ".avif", ".tif", ".tiff", ".jfif",
            ".jp2", ".j2k", ".jxl", ".svg", ".ico", ".cur",
            ".psd", ".psb", ".mpo", ".insp",
        };
        s.unite(rawExtensions());
        return s;
    }();
    return set;
}

const QSet<QString> &videoExtensions()
{
    static const QSet<QString> set = {
        ".mp4", ".mov", ".avi", ".mkv", ".webm", ".m4v", ".3gp", ".3gpp",
        ".wmv", ".flv", ".f4v", ".mpg", ".mpeg", ".m2ts", ".mts", ".ts",
        ".ogv", ".ogg", ".vob", ".asf", ".rm", ".rmvb",
    };
    return set;
}

QString extensionOf(const QString &nameOrPath)
{
    const QString name = QFileInfo(nameOrPath).fileName();
    const int dot = name.lastIndexOf('.');
    if (dot <= 0)
        return {};
    return name.mid(dot).toLower();
}

bool isSupported(const QString &nameOrPath)
{
    const QString ext = extensionOf(nameOrPath);
    return imageExtensions().contains(ext) || videoExtensions().contains(ext);
}

bool isVideoPath(const QString &nameOrPath)
{
    return videoExtensions().contains(extensionOf(nameOrPath));
}

bool isRawPath(const QString &nameOrPath)
{
    return rawExtensions().contains(extensionOf(nameOrPath));
}

} // namespace MediaTypes
