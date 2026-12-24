#include "scanner.h"

#include "exif.h"
#include "mediatypes.h"
#include "videodate.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <cmath>

Scanner::Scanner(bool showHidden) : m_showHidden(showHidden) {}

QVector<PhotoItem> Scanner::scan(const QString &rootPath,
                                 const QHash<QString, PhotoItem> &cached,
                                 const GpsCallback &onGps) const
{
    QVector<PhotoItem> out;
    const QDir root(QFileInfo(rootPath).absoluteFilePath());
    if (!root.exists())
        return out;
    auto walk = [&](auto &&self, const QDir &dir, const QString &relAlbum, bool isRoot) -> void {
        if (!m_showHidden && QFile::exists(dir.filePath(QStringLiteral(".nomedia"))))
            return;
        const QFileInfoList entries = dir.entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
            QDir::Name);
        for (const QFileInfo &fi : entries) {
            const QString name = fi.fileName();
            if (fi.isSymLink())
                continue;
            if (isRoot && name == QLatin1String(".trash"))
                continue;
            const bool hidden = name.startsWith(QLatin1Char('.'));
            if (hidden && !m_showHidden)
                continue;
            if (fi.isDir()) {
                const QString rel = relAlbum.isEmpty() ? name : relAlbum + QLatin1Char('/') + name;
                self(self, QDir(fi.absoluteFilePath()), rel, false);
                continue;
            }
            if (!fi.isFile() || !MediaTypes::isSupported(name))
                continue;
            PhotoItem item;
            item.path = fi.absoluteFilePath();
            item.name = name;
            item.album = relAlbum;
            item.sizeBytes = fi.size();
            item.modifiedAtMs = fi.lastModified().toMSecsSinceEpoch();
            item.isVideo = MediaTypes::isVideoPath(name);
            const auto old = cached.constFind(item.path);
            const bool unchanged = old != cached.constEnd() &&
                                   old->sizeBytes == item.sizeBytes &&
                                   old->modifiedAtMs == item.modifiedAtMs &&
                                   old->isVideo == item.isVideo;
            if (unchanged) {
                item.dateTakenMs = old->dateTakenMs;
                item.aspectRatioKnown = old->aspectRatioKnown;
                if (!item.isVideo && std::isfinite(old->aspectRatio) && old->aspectRatio > 0.0)
                    item.aspectRatio = old->aspectRatio;
            } else if (item.isVideo) {
                item.dateTakenMs = VideoDate::readDateTaken(item.path);
            } else {
                const ImageMetadata meta = Exif::readMetadata(item.path);
                item.dateTakenMs = meta.dateTakenMs;
                if (meta.dimensions.isValid()) {
                    item.aspectRatio = double(meta.dimensions.width) / double(meta.dimensions.height);
                    item.aspectRatioKnown = true;
                }
                if (onGps && Gps::isCandidate(name) && !meta.gpsTruncated)
                    onGps(item, meta.gps);
            }
            out.push_back(item);
        }
    };
    walk(walk, root, QString(), true);

    std::sort(out.begin(), out.end(), [](const PhotoItem &a, const PhotoItem &b) {
        if (a.modifiedAtMs != b.modifiedAtMs)
            return a.modifiedAtMs > b.modifiedAtMs;
        return a.path < b.path;
    });
    return out;
}
