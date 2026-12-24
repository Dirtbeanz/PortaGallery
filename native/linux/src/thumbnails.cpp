#include "thumbnails.h"

#include "exif.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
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

double trustedRatioFor(const PhotoItem &item)
{
    if (item.isVideo || !item.aspectRatioKnown || !std::isfinite(item.aspectRatio) ||
        item.aspectRatio <= 0.0)
        return -1.0;
    return item.aspectRatio;
}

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

QByteArray encodeScaledJpeg(QImage image, int quality = 70)
{
    const QSize size = ThumbnailCache::scaledSizeFor(image.width(), image.height(), 320);
    if (image.width() > size.width() || image.height() > size.height())
        image = image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QByteArray out;
    QBuffer buffer(&out);
    buffer.open(QIODevice::WriteOnly);
    return image.save(&buffer, "JPEG", quality) ? out : QByteArray();
}

QByteArray decodeThumbnail(const PhotoItem &item)
{
    QImageReader reader(item.path);
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull())
        return {};
    return encodeScaledJpeg(image, 70);
}

QString findTool(const QString &name)
{
    return QStandardPaths::findExecutable(name);
}

bool runTool(const QString &exe, const QStringList &args, int timeoutMs = 20000)
{
    if (exe.isEmpty())
        return false;
    QProcess process;
    process.start(exe, args);
    if (!process.waitForStarted(3000))
        return false;
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished(2000);
        return false;
    }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

QByteArray readBytes(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

QByteArray decodeWithMagick(const PhotoItem &item)
{
    for (const QString &name : {QStringLiteral("magick"), QStringLiteral("convert")}) {
        const QString exe = findTool(name);
        if (exe.isEmpty())
            continue;
        QTemporaryDir temp;
        if (!temp.isValid())
            continue;
        const QString out = QDir(temp.path()).filePath(QStringLiteral("thumb.jpg"));
        const QStringList args = {
            QStringLiteral("-limit"), QStringLiteral("thread"), QStringLiteral("1"),
            QStringLiteral("-limit"), QStringLiteral("memory"), QStringLiteral("128MiB"),
            QStringLiteral("-limit"), QStringLiteral("map"), QStringLiteral("256MiB"),
            item.path + QStringLiteral("[0]"),
            QStringLiteral("-auto-orient"),
            QStringLiteral("-thumbnail"), QStringLiteral("320x320>"),
            QStringLiteral("-quality"), QStringLiteral("70"),
            out,
        };
        if (runTool(exe, args)) {
            const QByteArray bytes = readBytes(out);
            if (!bytes.isEmpty())
                return bytes;
        }
    }
    const QString heif = findTool(QStringLiteral("heif-thumbnailer"));
    if (!heif.isEmpty()) {
        QTemporaryDir temp;
        if (temp.isValid()) {
            const QString out = QDir(temp.path()).filePath(QStringLiteral("thumb.png"));
            if (runTool(heif, {QStringLiteral("-s"), QStringLiteral("320"), item.path, out})) {
                QImage image;
                if (image.load(out))
                    return encodeScaledJpeg(image, 70);
            }
        }
    }
    return {};
}

QByteArray videoFrameWithFfmpeg(const PhotoItem &item)
{
    const QString exe = findTool(QStringLiteral("ffmpeg"));
    if (exe.isEmpty())
        return {};
    // Try one second in, then the start for clips shorter than a second.
    for (const QString &seek : {QStringLiteral("1"), QStringLiteral("0")}) {
        QTemporaryDir temp;
        if (!temp.isValid())
            break;
        const QString out = QDir(temp.path()).filePath(QStringLiteral("thumb.jpg"));
        const QStringList args = {
            QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
            QStringLiteral("-loglevel"), QStringLiteral("error"),
            QStringLiteral("-threads"), QStringLiteral("1"),
            QStringLiteral("-filter_threads"), QStringLiteral("1"),
            QStringLiteral("-filter_complex_threads"), QStringLiteral("1"),
            QStringLiteral("-ss"), seek,
            QStringLiteral("-i"), item.path,
            QStringLiteral("-frames:v"), QStringLiteral("1"),
            QStringLiteral("-an"),
            QStringLiteral("-vf"),
            QStringLiteral("scale=w='min(320,iw)':h='min(320,ih)':force_original_aspect_ratio=decrease"),
            QStringLiteral("-threads"), QStringLiteral("1"),
            QStringLiteral("-q:v"), QStringLiteral("5"),
            QStringLiteral("-y"), out,
        };
        if (runTool(exe, args)) {
            const QByteArray bytes = readBytes(out);
            if (!bytes.isEmpty())
                return bytes;
        }
    }
    return {};
}

QByteArray videoFrameWithMpv(const PhotoItem &item)
{
    const QString exe = findTool(QStringLiteral("mpv"));
    if (exe.isEmpty())
        return {};
    for (const QString &seek : {QStringLiteral("1"), QStringLiteral("0")}) {
        QTemporaryDir temp;
        if (!temp.isValid())
            break;
        const QStringList args = {
            QStringLiteral("--no-config"), QStringLiteral("--terminal=no"),
            QStringLiteral("--really-quiet"), QStringLiteral("--no-audio"),
            QStringLiteral("--vo=image"), QStringLiteral("--vo-image-format=jpeg"),
            QStringLiteral("--vo-image-outdir=") + temp.path(),
            QStringLiteral("--start=") + seek,
            QStringLiteral("--frames=1"), item.path,
        };
        if (!runTool(exe, args))
            continue;
        const QFileInfoList files = QDir(temp.path()).entryInfoList(QDir::Files, QDir::Name);
        for (const QFileInfo &file : files) {
            QImage image;
            if (image.load(file.absoluteFilePath())) {
                const QByteArray bytes = encodeScaledJpeg(image, 70);
                if (!bytes.isEmpty())
                    return bytes;
            }
        }
    }
    return {};
}

QByteArray videoThumbnail(const PhotoItem &item)
{
    QByteArray bytes = videoFrameWithFfmpeg(item);
    if (bytes.isEmpty())
        bytes = videoFrameWithMpv(item);
    return bytes;
}

} // namespace

QByteArray ThumbnailCache::makeThumbnail(const PhotoItem &item) const
{
    if (item.isVideo)
        return videoThumbnail(item);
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
    QByteArray decoded = decodeThumbnail(item);
    if (decoded.isEmpty())
        decoded = decodeWithMagick(item);
    return decoded;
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
