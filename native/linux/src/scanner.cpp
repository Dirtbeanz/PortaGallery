#include "scanner.h"

#include <QDir>
#include <QFileInfo>
#include <QImageIOHandler>
#include <QImageReader>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <utility>

namespace {

const QSet<QString> &imageExtensions() {
    static const QSet<QString> extensions = {
        QStringLiteral("jpg"),       QStringLiteral("jpeg"),
        QStringLiteral("jpe"),       QStringLiteral("png"),
        QStringLiteral("gif"),       QStringLiteral("bmp"),
        QStringLiteral("webp"),      QStringLiteral("heic"),
        QStringLiteral("heif"),      QStringLiteral("avif"),
        QStringLiteral("tif"),       QStringLiteral("tiff"),
        QStringLiteral("jfif"),      QStringLiteral("jp2"),
        QStringLiteral("j2k"),       QStringLiteral("jxl"),
        QStringLiteral("svg"),       QStringLiteral("ico"),
        QStringLiteral("cur"),       QStringLiteral("psd"),
        QStringLiteral("psb"),       QStringLiteral("mpo"),
        QStringLiteral("insp"),      QStringLiteral("raw"),
        QStringLiteral("dng"),       QStringLiteral("cr2"),
        QStringLiteral("cr3"),       QStringLiteral("crw"),
        QStringLiteral("nef"),       QStringLiteral("nrw"),
        QStringLiteral("arw"),       QStringLiteral("srf"),
        QStringLiteral("sr2"),       QStringLiteral("orf"),
        QStringLiteral("rw2"),       QStringLiteral("pef"),
        QStringLiteral("raf"),       QStringLiteral("3fr"),
        QStringLiteral("fff"),       QStringLiteral("mef"),
        QStringLiteral("mos"),       QStringLiteral("mrw"),
        QStringLiteral("x3f"),       QStringLiteral("erf"),
        QStringLiteral("rwl"),       QStringLiteral("kdc"),
        QStringLiteral("dcr"),       QStringLiteral("ari"),
        QStringLiteral("srw"),       QStringLiteral("iiq"),
        QStringLiteral("r3d"),       QStringLiteral("ptx"),
        QStringLiteral("cap"),       QStringLiteral("rwz"),
    };
    return extensions;
}

const QSet<QString> &videoExtensions() {
    static const QSet<QString> extensions = {
        QStringLiteral("mp4"),  QStringLiteral("mov"),
        QStringLiteral("avi"),  QStringLiteral("mkv"),
        QStringLiteral("webm"), QStringLiteral("m4v"),
        QStringLiteral("3gp"),  QStringLiteral("3gpp"),
        QStringLiteral("wmv"),  QStringLiteral("flv"),
        QStringLiteral("f4v"),  QStringLiteral("mpg"),
        QStringLiteral("mpeg"), QStringLiteral("m2ts"),
        QStringLiteral("mts"),  QStringLiteral("ts"),
        QStringLiteral("ogv"),  QStringLiteral("ogg"),
        QStringLiteral("vob"),  QStringLiteral("asf"),
        QStringLiteral("rm"),   QStringLiteral("rmvb"),
    };
    return extensions;
}

QString extensionLower(const QString &fileName) {
    const int dot = fileName.lastIndexOf(QLatin1Char('.'));
    if (dot <= 0 || dot + 1 >= fileName.size()) return {};
    return fileName.mid(dot + 1).toLower();
}

}  // namespace

double Scanner::imageAspectRatio(const QString &path) {
    QImageReader reader(path);
    if (!reader.canRead()) return 1.0;
    QSize size = reader.size();
    if (!size.isValid() || size.width() <= 0 || size.height() <= 0) {
        return 1.0;
    }
    const QImageIOHandler::Transformations transform = reader.transformation();
    if (transform & QImageIOHandler::TransformationRotate90 ||
        transform & QImageIOHandler::TransformationRotate270) {
        size.transpose();
    }
    const double ratio =
        static_cast<double>(size.width()) / static_cast<double>(size.height());
    return std::isfinite(ratio) && ratio > 0.0 ? ratio : 1.0;
}

ScanResult Scanner::scan(const QString &rootPath, bool showHidden) {
    ScanResult result;
    if (rootPath.trimmed().isEmpty()) {
        result.error = QStringLiteral("Library folder is not set");
        return result;
    }
    const QString root =
        QDir::cleanPath(QFileInfo(rootPath).absoluteFilePath());
    const QFileInfo rootInfo(root);
    if (!rootInfo.exists() || !rootInfo.isDir()) {
        result.error = QStringLiteral("Library folder does not exist: %1").arg(root);
        return result;
    }

    struct PendingDir {
        QString path;
        QString album;
    };
    QList<PendingDir> pending;
    pending.append({root, QString()});

    const QDir::Filters filters = QDir::Files | QDir::Dirs |
                                  QDir::NoDotAndDotDot | QDir::Hidden |
                                  QDir::System;
    int cursor = 0;
    while (cursor < pending.size()) {
        const PendingDir current = pending.at(cursor++);
        QDir dir(current.path);
        if (!showHidden &&
            QFileInfo(dir.filePath(QStringLiteral(".nomedia"))).isFile()) {
            continue;
        }
        const QFileInfoList entries = dir.entryInfoList(filters, QDir::Name);
        for (const QFileInfo &entry : entries) {
            if (entry.isSymLink()) continue;
            const QString name = entry.fileName();
            if (entry.isDir()) {
                if (name == QStringLiteral(".trash")) continue;
                if (!showHidden && name.startsWith(QLatin1Char('.'))) continue;
                const QString album = current.album.isEmpty()
                                          ? name
                                          : current.album + QLatin1Char('/') + name;
                pending.append({entry.absoluteFilePath(), album});
                continue;
            }
            if (!entry.isFile()) continue;
            if (!showHidden && name.startsWith(QLatin1Char('.'))) continue;
            const QString ext = extensionLower(name);
            const bool isVideo = videoExtensions().contains(ext);
            if (!isVideo && !imageExtensions().contains(ext)) continue;

            Photo photo;
            photo.path = QDir::cleanPath(entry.absoluteFilePath());
            photo.name = name;
            photo.album = current.album;
            photo.sizeBytes = entry.size();
            photo.modifiedAt = entry.lastModified().toMSecsSinceEpoch();
            photo.isVideo = isVideo;
            photo.aspectRatio =
                isVideo ? (16.0 / 9.0) : imageAspectRatio(photo.path);
            photo.exifDateTaken = photo.dateTaken;
            result.photos.append(std::move(photo));
        }
    }

    std::sort(result.photos.begin(), result.photos.end(),
              [](const Photo &a, const Photo &b) {
                  if (a.modifiedAt != b.modifiedAt) {
                      return a.modifiedAt > b.modifiedAt;
                  }
                  return a.path < b.path;
              });
    result.ok = true;
    return result;
}
