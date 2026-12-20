#pragma once

#include <QByteArray>
#include <QString>
#include <optional>

struct Dimensions {
    int width = 0;
    int height = 0;
    bool isValid() const { return width > 0 && height > 0; }
};

struct EmbeddedThumbnail {
    QByteArray bytes;
    int width = 0;
    int height = 0;
    int orientation = 1;
};

/** EXIF date, orientation, dimensions, and embedded thumbnail readers. */
namespace Exif {

QByteArray readPrefix(const QString &path, qint64 maxBytes);

bool isJpeg(const QByteArray &bytes);
bool isHeic(const QByteArray &bytes);

/** JPEG EXIF or HEIC/HEIF capture date in Unix milliseconds, or nullopt.
 *  Order: Original, Digitized, DateTime. */
std::optional<qint64> readDateTaken(const QString &path);
/** Capture date from a HEIC/HEIF container's Exif item, or nullopt. */
std::optional<qint64> readHeicDate(const QString &path);
std::optional<qint64> parseJpegDate(const QByteArray &header);
std::optional<qint64> parseTiffDate(const QByteArray &data, int tiff);

int readOrientation(const QString &path);
int parseOrientation(const QByteArray &data, int start, int length);

/** Display dimensions: raw JPEG size, swapped for EXIF orientation 5..8. */
Dimensions readDimensions(const QString &path);
Dimensions dimensionsFromJpeg(const QByteArray &header);
Dimensions jpegDimensionsRaw(const QByteArray &bytes);

std::optional<EmbeddedThumbnail> readEmbeddedThumbnail(const QString &path);

} // namespace Exif
