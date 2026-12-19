#include "thumbnails.h"

#include "exif.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QSaveFile>
#include <QTransform>
#include <cmath>

namespace ThumbnailKey {

QString key(const QString &path, qint64 sizeBytes, qint64 modifiedAtMs)
{
    const QString raw = QStringLiteral("%1|%2|%3").arg(path).arg(sizeBytes).arg(modifiedAtMs);
    quint32 hash = 0x811c9dc5u;
    for (const QChar c : raw) {
        hash ^= c.unicode();
        hash *= 0x01000193u;
    }
    return QString::number(hash, 16);
}

QString targetPath(const QString &dir, const PhotoItem &item)
{
    return QDir(dir).filePath(key(item.path, item.sizeBytes, item.modifiedAtMs) + QStringLiteral(".jpg"));
}

} // namespace ThumbnailKey

ThumbnailCache::ThumbnailCache(const QString &dir) : m_dir(dir) {}

QString ThumbnailCache::targetFor(const PhotoItem &item) const
{
    return ThumbnailKey::targetPath(m_dir, item);
}

QSize ThumbnailCache::scaledSizeFor(int width, int height, int longestSide)
{
    if (width <= 0 || height <= 0)
        return {};
    if (width >= height)
        return {longestSide, std::max(1, int(std::lround(double(height) * longestSide / width)))};
    return {std::max(1, int(std::lround(double(width) * longestSide / height))), longestSide};
}

bool ThumbnailCache::cachedIsValid(const QString &target, const PhotoItem &item, double trustedRatio) const
{
    const Dimensions dims = Exif::readDimensions(target);
    if (!dims.isValid())
        return false;
    const double thumbRatio = double(dims.width) / double(dims.height);
    if (trustedRatio > 0.0)
        return std::abs(thumbRatio - trustedRatio) / trustedRatio <= RatioTolerance;
    if (item.isVideo)
        return true;
    const Dimensions original = Exif::readDimensions(item.path);
    if (original.isValid()) {
        const double originalRatio = double(original.width) / double(original.height);
        if (std::abs(thumbRatio - originalRatio) / originalRatio > RatioTolerance)
            return false;
    }
    const int orientation = Exif::readOrientation(item.path);
    return orientation != 2 && orientation != 3 && orientation != 4 &&
           orientation != 5 && orientation != 7;
}

namespace {

QByteArray rotateJpeg(const QByteArray &jpeg, int orientation)
{
    QImage image;
    if (!image.loadFromData(jpeg, "JPEG"))
        return {};
    QTransform transform;
    if (orientation == 3)
        transform.rotate(180);
    else if (orientation == 6)
        transform.rotate(90);
    else if (orientation == 8)
        transform.rotate(270);
    else
        return {};
    image = image.transformed(transform);
    QByteArray out;
    QBuffer buffer(&out);
    buffer.open(QIODevice::WriteOnly);
    return image.save(&buffer, "JPEG", 80) ? out : QByteArray();
}

QByteArray decodeThumbnail(const PhotoItem &item)
{
    QImageReader reader(item.path);
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull())
        return {};
    const QSize size = ThumbnailCache::scaledSizeFor(image.width(), image.height(), 320);
    if (image.width() > size.width() || image.height() > size.height())
        image = image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QByteArray out;
    QBuffer buffer(&out);
    buffer.open(QIODevice::WriteOnly);
    return image.save(&buffer, "JPEG", 70) ? out : QByteArray();
}

} // namespace

QByteArray ThumbnailCache::makeThumbnail(const PhotoItem &item) const
{
    if (!item.isVideo) {
        if (const auto embedded = Exif::readEmbeddedThumbnail(item.path)) {
            const int longest = std::max(embedded->width, embedded->height);
            if (longest >= EmbeddedMinSide && embedded->bytes.size() <= EmbeddedMaxBytes) {
                QByteArray out;
                if (embedded->orientation == 1)
                    out = embedded->bytes;
                else if (embedded->orientation == 3 || embedded->orientation == 6 || embedded->orientation == 8)
                    out = rotateJpeg(embedded->bytes, embedded->orientation);
                if (!out.isEmpty())
                    return out;
            }
        }
    }
    return decodeThumbnail(item);
}

bool ThumbnailCache::writeAtomically(const QString &target, const QByteArray &bytes)
{
    const QDir dir = QFileInfo(target).absoluteDir();
    if (!dir.exists() && !dir.mkpath(QStringLiteral(".")))
        return false;
    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(bytes);
    return file.commit();
}

QString ThumbnailCache::get(const PhotoItem &item, double trustedRatio) const
{
    const QString target = targetFor(item);
    if (QFileInfo::exists(target)) {
        if (cachedIsValid(target, item, trustedRatio))
            return target;
        QFile::remove(target);
    }
    const QByteArray bytes = makeThumbnail(item);
    if (bytes.isEmpty())
        return {};
    return writeAtomically(target, bytes) ? target : QString();
}
