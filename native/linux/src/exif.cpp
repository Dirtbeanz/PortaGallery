#include "exif.h"

#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QTime>
#include <QList>
#include <QVector>
#include <utility>

namespace {

struct JpegSegment {
    int marker = 0;
    int dataStart = 0;
    int dataLength = 0;
    int end = 0;
};

bool isSof(int marker)
{
    return marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC;
}

int u16(const QByteArray &b, int pos, bool little)
{
    if (pos < 0 || pos + 2 > b.size())
        return -1;
    const auto *p = reinterpret_cast<const unsigned char *>(b.constData() + pos);
    return little ? (p[0] | (p[1] << 8)) : ((p[0] << 8) | p[1]);
}

quint32 u32(const QByteArray &b, int pos, bool little)
{
    if (pos < 0 || pos + 4 > b.size())
        return 0;
    const auto *p = reinterpret_cast<const unsigned char *>(b.constData() + pos);
    if (little)
        return p[0] | (p[1] << 8) | (p[2] << 16) | (quint32(p[3]) << 24);
    return (quint32(p[0]) << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

bool hasExifHeader(const QByteArray &b, int start)
{
    static const char magic[] = "Exif\0\0";
    return start >= 0 && start + 6 <= b.size() && b.mid(start, 6) == QByteArray(magic, 6);
}

QVector<JpegSegment> jpegSegments(const QByteArray &header)
{
    QVector<JpegSegment> out;
    if (!Exif::isJpeg(header))
        return out;
    int off = 2;
    while (off + 4 <= header.size()) {
        if (static_cast<unsigned char>(header[off]) != 0xFF) {
            off++;
            continue;
        }
        const int marker = static_cast<unsigned char>(header[off + 1]);
        if (marker == 0xFF) {
            off++;
            continue;
        }
        if (marker == 0xD8 || marker == 0xD9) {
            off += 2;
            continue;
        }
        if (marker == 0xDA)
            break;
        if (marker >= 0xD0 && marker <= 0xD7) {
            off += 2;
            continue;
        }
        const int segLen = (static_cast<unsigned char>(header[off + 2]) << 8) |
                           static_cast<unsigned char>(header[off + 3]);
        if (segLen < 2)
            break;
        const int segEnd = off + 2 + segLen;
        out.push_back({marker, off + 4, segLen - 2, segEnd});
        if (segEnd > header.size() || isSof(marker))
            break;
        off = segEnd;
    }
    return out;
}

int digits(const QString &s, int pos, int count)
{
    int value = 0;
    for (int i = 0; i < count; i++) {
        const QChar c = s[pos + i];
        if (c < '0' || c > '9')
            return -1;
        value = value * 10 + (c.unicode() - '0');
    }
    return value;
}

std::optional<qint64> parseExifDateText(const QByteArray &raw)
{
    if (raw.size() < 19)
        return std::nullopt;
    const QString s = QString::fromLatin1(raw.constData(), 19);
    if (s[4] != ':' || s[7] != ':' || s[10] != ' ' || s[13] != ':' || s[16] != ':')
        return std::nullopt;
    const int y = digits(s, 0, 4), mo = digits(s, 5, 2), d = digits(s, 8, 2);
    const int h = digits(s, 11, 2), mi = digits(s, 14, 2), se = digits(s, 17, 2);
    if (y < 1901 || y > 2099 || mo < 1 || d < 1)
        return std::nullopt;
    const QDate date(y, mo, d);
    const QTime time(h, mi, se);
    if (!date.isValid() || !time.isValid())
        return std::nullopt;
    return QDateTime(date, time).toMSecsSinceEpoch();
}

std::optional<qint64> exifDateValue(const QByteArray &b, int tiff, int entry, bool little)
{
    if (entry + 12 > b.size())
        return std::nullopt;
    const int type = u16(b, entry + 2, little);
    const quint32 count = u32(b, entry + 4, little);
    if (type != 2 || count < 19 || count > 128)
        return std::nullopt;
    const qint64 offset = (count > 4) ? qint64(tiff) + u32(b, entry + 8, little) : qint64(entry + 8);
    if (offset < 0 || offset + 19 > b.size())
        return std::nullopt;
    return parseExifDateText(b.mid(static_cast<int>(offset), 19));
}

std::optional<qint64> parseExifApp1(const QByteArray &b, int start, int length)
{
    if (length < 14 || start < 0 || start + 14 > b.size() || !hasExifHeader(b, start))
        return std::nullopt;
    return Exif::parseTiffDate(b, start + 6);
}

Dimensions dimensionsAt(const QByteArray &b, int dataStart)
{
    if (dataStart + 5 > b.size())
        return {};
    const int h = (static_cast<unsigned char>(b[dataStart + 1]) << 8) | static_cast<unsigned char>(b[dataStart + 2]);
    const int w = (static_cast<unsigned char>(b[dataStart + 3]) << 8) | static_cast<unsigned char>(b[dataStart + 4]);
    if (w <= 0 || h <= 0)
        return {};
    return {w, h};
}

struct ThumbScan {
    std::optional<EmbeddedThumbnail> thumb;
    bool needMore = false;
};

ThumbScan thumbFromApp1(const QByteArray &b, int start, int length)
{
    if (length < 14 || start + 8 > b.size() || !hasExifHeader(b, start))
        return {};
    const int tiff = start + 6;
    const bool little = b[tiff] == 'I';
    const int tag = u16(b, tiff + 2, little);
    if (tag != 0x002A && tag != 0x2A00)
        return {};
    const int ifd0 = tiff + static_cast<int>(u32(b, tiff + 4, little));
    if (ifd0 < 0 || ifd0 + 2 > b.size())
        return {};
    const int count0 = u16(b, ifd0, little);
    const qint64 nextLong = qint64(ifd0) + 2 + qint64(count0) * 12;
    if (nextLong + 4 > b.size() || count0 < 0)
        return {};
    const quint32 ifd1Offset = u32(b, static_cast<int>(nextLong), little);
    if (ifd1Offset == 0)
        return {};
    const int ifd1 = tiff + static_cast<int>(ifd1Offset);
    if (ifd1 < 0 || ifd1 + 2 > b.size())
        return {};
    const int count1 = u16(b, ifd1, little);
    int entry = ifd1 + 2;
    qint64 thumbOffset = -1, thumbLength = -1;
    for (int i = 0; i < count1 && entry + 12 <= b.size(); i++, entry += 12) {
        const int t = u16(b, entry, little);
        if (t == 0x0201)
            thumbOffset = u32(b, entry + 8, little);
        if (t == 0x0202)
            thumbLength = u32(b, entry + 8, little);
    }
    if (thumbOffset < 0 || thumbLength < 0)
        return {};
    const qint64 begin = qint64(tiff) + thumbOffset;
    const qint64 end = begin + thumbLength;
    if (end > b.size())
        return {std::nullopt, true};
    if (thumbLength < 100 || begin < 0)
        return {};
    const QByteArray thumb = b.mid(static_cast<int>(begin), static_cast<int>(thumbLength));
    if (!Exif::isJpeg(thumb))
        return {};
    const Dimensions dims = Exif::jpegDimensionsRaw(thumb);
    if (!dims.isValid())
        return {};
    return {EmbeddedThumbnail{thumb, dims.width, dims.height, Exif::parseOrientation(b, start, length)}, false};
}

ThumbScan scanThumb(const QByteArray &header)
{
    if (header.size() < 16 || !Exif::isJpeg(header))
        return {};
    for (const JpegSegment &seg : jpegSegments(header)) {
        if (seg.marker != 0xE1)
            continue;
        if (seg.end > header.size())
            return {std::nullopt, true};
        const ThumbScan result = thumbFromApp1(header, seg.dataStart, seg.dataLength);
        if (result.thumb || result.needMore)
            return result;
    }
    return {};
}

} // namespace

namespace Exif {

QByteArray readPrefix(const QString &path, qint64 maxBytes)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.read(maxBytes);
}

bool isJpeg(const QByteArray &bytes)
{
    return bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF &&
           static_cast<unsigned char>(bytes[1]) == 0xD8;
}

bool isHeic(const QByteArray &bytes)
{
    if (bytes.size() < 12 || bytes.mid(4, 4) != "ftyp")
        return false;
    const QByteArray major = bytes.mid(8, 4);
    static const QList<QByteArray> brands = {"heic", "heix", "mif1", "msf1", "heif", "hevc", "hevx"};
    return brands.contains(major);
}

std::optional<qint64> parseTiffDate(const QByteArray &data, int tiff)
{
    if (tiff < 0 || tiff + 8 > data.size())
        return std::nullopt;
    const bool little = data[tiff] == 'I';
    if (u16(data, tiff + 2, little) != 0x002A)
        return std::nullopt;
    const qint64 ifd0Long = qint64(tiff) + u32(data, tiff + 4, little);
    if (ifd0Long < 0 || ifd0Long + 2 > data.size())
        return std::nullopt;
    const int ifd0 = static_cast<int>(ifd0Long);
    const int count0 = u16(data, ifd0, little);
    int entry = ifd0 + 2;
    std::optional<qint64> modification;
    qint64 exifIfdOffset = -1;
    for (int i = 0; i < count0 && entry + 12 <= data.size(); i++, entry += 12) {
        const int tag = u16(data, entry, little);
        if (tag == 0x0132 && !modification)
            modification = exifDateValue(data, tiff, entry, little);
        else if (tag == 0x8769)
            exifIfdOffset = u32(data, entry + 8, little);
    }
    if (exifIfdOffset >= 0) {
        const qint64 exifIfdLong = qint64(tiff) + exifIfdOffset;
        if (exifIfdLong >= 0 && exifIfdLong + 2 <= data.size()) {
            const int exifIfd = static_cast<int>(exifIfdLong);
            const int countE = u16(data, exifIfd, little);
            int e = exifIfd + 2;
            std::optional<qint64> original, digitized;
            for (int j = 0; j < countE && e + 12 <= data.size(); j++, e += 12) {
                const int tag = u16(data, e, little);
                if (tag == 0x9003 && !original)
                    original = exifDateValue(data, tiff, e, little);
                else if (tag == 0x9004 && !digitized)
                    digitized = exifDateValue(data, tiff, e, little);
            }
            if (original)
                return original;
            if (digitized)
                return digitized;
        }
    }
    return modification;
}

std::optional<qint64> parseJpegDate(const QByteArray &header)
{
    for (const JpegSegment &seg : jpegSegments(header)) {
        if (seg.marker != 0xE1)
            continue;
        if (seg.end > header.size())
            break;
        if (const auto date = parseExifApp1(header, seg.dataStart, seg.dataLength))
            return date;
    }
    return std::nullopt;
}

std::optional<qint64> readDateTaken(const QString &path)
{
    const QByteArray header = readPrefix(path, 65536);
    if (header.isEmpty())
        return std::nullopt;
    return parseJpegDate(header);
}

int parseOrientation(const QByteArray &b, int start, int length)
{
    if (length < 14 || start < 0 || start + 14 > b.size() || !hasExifHeader(b, start))
        return 1;
    const int tiff = start + 6;
    const bool little = b[tiff] == 'I';
    if (u16(b, tiff + 2, little) != 0x002A)
        return 1;
    const qint64 ifd0Long = qint64(tiff) + u32(b, tiff + 4, little);
    if (ifd0Long < 0 || ifd0Long + 2 > b.size())
        return 1;
    const int ifd0 = static_cast<int>(ifd0Long);
    const int count = u16(b, ifd0, little);
    int ifd = ifd0 + 2;
    for (int i = 0; i < count && ifd + 12 <= b.size(); i++, ifd += 12) {
        const int tag = u16(b, ifd, little);
        const int type = u16(b, ifd + 2, little);
        const quint32 cnt = u32(b, ifd + 4, little);
        if (tag == 0x0112 && type == 3 && cnt == 1) {
            const int value = u16(b, ifd + 8, little);
            return value >= 1 && value <= 8 ? value : 1;
        }
    }
    return 1;
}

int readOrientation(const QString &path)
{
    const QByteArray header = readPrefix(path, 65536);
    for (const JpegSegment &seg : jpegSegments(header)) {
        if (seg.marker == 0xE1) {
            const int orientation = parseOrientation(header, seg.dataStart, seg.dataLength);
            if (orientation != 1)
                return orientation;
        }
    }
    return 1;
}

Dimensions dimensionsFromJpeg(const QByteArray &header)
{
    int orientation = 1;
    for (const JpegSegment &seg : jpegSegments(header)) {
        if (seg.marker == 0xE1) {
            const int found = parseOrientation(header, seg.dataStart, seg.dataLength);
            if (found != 1)
                orientation = found;
        } else if (isSof(seg.marker)) {
            Dimensions dims = dimensionsAt(header, seg.dataStart);
            if (!dims.isValid())
                return {};
            if (orientation >= 5 && orientation <= 8)
                std::swap(dims.width, dims.height);
            return dims;
        }
    }
    return {};
}

Dimensions readDimensions(const QString &path)
{
    const QByteArray header = readPrefix(path, 65536);
    if (header.isEmpty())
        return {};
    return dimensionsFromJpeg(header);
}

Dimensions jpegDimensionsRaw(const QByteArray &bytes)
{
    for (const JpegSegment &seg : jpegSegments(bytes)) {
        if (isSof(seg.marker))
            return dimensionsAt(bytes, seg.dataStart);
    }
    return {};
}

std::optional<EmbeddedThumbnail> readEmbeddedThumbnail(const QString &path)
{
    const QByteArray small = readPrefix(path, 65536);
    if (small.isEmpty())
        return std::nullopt;
    ThumbScan quick = scanThumb(small);
    if (quick.thumb)
        return quick.thumb;
    if (!quick.needMore)
        return std::nullopt;
    const QByteArray large = readPrefix(path, 262144);
    return scanThumb(large).thumb;
}

} // namespace Exif
