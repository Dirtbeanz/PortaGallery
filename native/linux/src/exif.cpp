#include "exif.h"

#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QTime>
#include <QList>
#include <QVector>
#include <cmath>
#include <limits>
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

/** Index of a TIFF header (II*\0 or MM\0*) in the first 64 bytes, or -1. */
int findTiffHeader(const QByteArray &payload)
{
    const int searchEnd = qMin(payload.size() - 3, 64);
    for (int i = 0; i < searchEnd; ++i) {
        const auto *p = reinterpret_cast<const unsigned char *>(payload.constData() + i);
        const bool little = p[0] == 'I' && p[1] == 'I' && p[2] == 0x2A && p[3] == 0x00;
        const bool big = p[0] == 'M' && p[1] == 'M' && p[2] == 0x00 && p[3] == 0x2A;
        if (little || big)
            return i;
    }
    return -1;
}

/** EXIF orientation (1..8) from IFD0 of a big- or little-endian TIFF block. */
int tiffOrientation(const QByteArray &b, int tiff)
{
    if (tiff < 0 || tiff + 8 > b.size())
        return 1;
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

int exifTypeSize(int type)
{
    switch (type) {
    case 1: case 2: case 6: case 7: return 1;
    case 3: case 8: return 2;
    case 4: case 9: case 11: return 4;
    case 5: case 10: case 12: return 8;
    default: return 1;
    }
}

struct GpsParse {
    std::optional<GeoPoint> point;
    bool truncated = false;
};

double gpsDms(const QByteArray &b, int pos, bool little)
{
    double value = 0.0;
    double divisor = 1.0;
    for (int i = 0; i < 3; ++i) {
        const quint32 num = u32(b, pos + i * 8, little);
        const quint32 den = u32(b, pos + i * 8 + 4, little);
        if (den == 0)
            return NAN;
        value += (double(num) / double(den)) / divisor;
        divisor *= 60.0;
    }
    return value;
}

GpsParse parseGpsFromTiff(const QByteArray &b, int tiff)
{
    GpsParse out;
    if (tiff < 0 || tiff + 8 > b.size()) {
        out.truncated = true;
        return out;
    }
    const bool little = b[tiff] == 'I';
    if (u16(b, tiff + 2, little) != 0x002A)
        return out;
    const quint32 ifd0Offset = u32(b, tiff + 4, little);
    const qint64 ifd0Long = qint64(tiff) + ifd0Offset;
    if (ifd0Offset < 8 || ifd0Long + 2 > b.size()) {
        out.truncated = true;
        return out;
    }
    const int ifd0 = int(ifd0Long);
    const int count0 = u16(b, ifd0, little);
    if (count0 < 0) {
        out.truncated = true;
        return out;
    }
    qint64 gpsOffset = -1;
    int pos = ifd0 + 2;
    for (int i = 0; i < count0; ++i, pos += 12) {
        if (pos + 12 > b.size()) {
            out.truncated = true;
            return out;
        }
        if (u16(b, pos, little) == 0x8825) {
            gpsOffset = qint64(u32(b, pos + 8, little));
            break;
        }
    }
    if (gpsOffset < 0)
        return out;
    const qint64 gpsLong = qint64(tiff) + gpsOffset;
    if (gpsLong + 2 > b.size()) {
        out.truncated = true;
        return out;
    }
    const int gps = int(gpsLong);
    const int count = u16(b, gps, little);
    if (count < 0) {
        out.truncated = true;
        return out;
    }

    struct Entry {
        int tag = 0;
        int type = 0;
        quint32 count = 0;
        int valuePos = 0;
    };
    QVector<Entry> entries;
    entries.reserve(count);
    pos = gps + 2;
    for (int i = 0; i < count; ++i, pos += 12) {
        if (pos + 12 > b.size()) {
            out.truncated = true;
            return out;
        }
        entries.push_back({u16(b, pos, little), u16(b, pos + 2, little), u32(b, pos + 4, little),
                           pos + 8});
    }
    const auto dataStart = [&](const Entry &e) -> int {
        const qint64 size = qint64(exifTypeSize(e.type)) * e.count;
        if (size <= 4)
            return e.valuePos;
        const qint64 start = qint64(tiff) + u32(b, e.valuePos, little);
        if (start < 0 || start + size > b.size()) {
            out.truncated = true;
            return -1;
        }
        return int(start);
    };
    const auto find = [&](int tag) -> const Entry * {
        for (const Entry &e : entries) {
            if (e.tag == tag)
                return &e;
        }
        return nullptr;
    };

    QString latRef, lonRef;
    const Entry *latEntry = find(0x0002);
    const Entry *lonEntry = find(0x0004);
    if (!latEntry || !lonEntry)
        return out;
    if (const Entry *ref = find(0x0001)) {
        if (ref->type == 2) {
            const int start = dataStart(*ref);
            if (start < 0)
                return out;
            latRef = QString::fromLatin1(b.constData() + start, qMin<int>(int(ref->count), b.size() - start));
        }
    }
    if (const Entry *ref = find(0x0003)) {
        if (ref->type == 2) {
            const int start = dataStart(*ref);
            if (start < 0)
                return out;
            lonRef = QString::fromLatin1(b.constData() + start, qMin<int>(int(ref->count), b.size() - start));
        }
    }
    if (latEntry->type != 5 || lonEntry->type != 5 || latEntry->count < 3 || lonEntry->count < 3)
        return out;
    const int latStart = dataStart(*latEntry);
    const int lonStart = dataStart(*lonEntry);
    if (out.truncated || latStart < 0 || lonStart < 0)
        return out;
    if (latStart + 24 > b.size() || lonStart + 24 > b.size()) {
        out.truncated = true;
        return out;
    }
    double lat = gpsDms(b, latStart, little);
    double lon = gpsDms(b, lonStart, little);
    const QString lr = latRef.trimmed().toUpper();
    const QString lo = lonRef.trimmed().toUpper();
    if (lr.startsWith('S'))
        lat = -lat;
    if (lo.startsWith('W'))
        lon = -lon;
    if (std::isfinite(lat) && std::isfinite(lon) && lat >= -90.0 && lat <= 90.0 &&
        lon >= -180.0 && lon <= 180.0 && !(lat == 0.0 && lon == 0.0)) {
        out.point = GeoPoint{lat, lon};
    }
    return out;
}

GpsParse parseJpegGpsFull(const QByteArray &header)
{
    GpsParse out;
    if (!Exif::isJpeg(header))
        return out;
    for (const JpegSegment &seg : jpegSegments(header)) {
        if (seg.end > header.size()) {
            out.truncated = true;
            break;
        }
        if (seg.marker != 0xE1)
            continue;
        if (seg.dataLength < 14 || seg.dataStart + 14 > header.size() ||
            !hasExifHeader(header, seg.dataStart))
            continue;
        const GpsParse parsed = parseGpsFromTiff(header, seg.dataStart + 6);
        if (parsed.point)
            return parsed;
        if (parsed.truncated) {
            out.truncated = true;
            return out;
        }
    }
    return out;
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

struct IsoBox {
    QByteArray type;
    int start = 0;
    int end = 0;
};

std::optional<IsoBox> nextIsoBox(const QByteArray &b, int off, int limit)
{
    if (limit > b.size())
        limit = b.size();
    if (off < 0 || off + 8 > limit)
        return std::nullopt;
    quint64 size = u32(b, off, false);
    int contentStart = off + 8;
    if (size == 1) {
        if (off + 16 > limit)
            return std::nullopt;
        const quint64 high = u32(b, off + 8, false);
        const quint64 low = u32(b, off + 12, false);
        size = (high << 32) | low;
        contentStart = off + 16;
    } else if (size == 0) {
        size = quint64(limit - off);
    }
    if (size < 8 || quint64(limit - off) < size)
        return std::nullopt;
    IsoBox box;
    box.type = b.mid(off + 4, 4);
    box.start = contentStart;
    box.end = off + int(size);
    if (box.start > box.end)
        return std::nullopt;
    return box;
}

std::optional<IsoBox> findIsoBox(const QByteArray &b, int start, int end, const QByteArray &type)
{
    int off = start;
    while (off < end) {
        const auto box = nextIsoBox(b, off, end);
        if (!box)
            return std::nullopt;
        if (box->type == type)
            return box;
        off = box->end;
    }
    return std::nullopt;
}

std::optional<int> heicExifItemId(const QByteArray &b, int start, int end)
{
    if (start + 4 > end)
        return std::nullopt;
    const int version = static_cast<unsigned char>(b[start]);
    int p = start + 4;
    quint64 count = 0;
    if (version == 0) {
        if (p + 2 > end)
            return std::nullopt;
        count = u16(b, p, false);
        p += 2;
    } else {
        if (p + 4 > end)
            return std::nullopt;
        count = u32(b, p, false);
        p += 4;
    }
    for (quint64 i = 0; i < count && p < end; ++i) {
        const auto box = nextIsoBox(b, p, end);
        if (!box)
            return std::nullopt;
        if (box->type == "infe" && box->start + 12 <= box->end) {
            const int infeVersion = static_cast<unsigned char>(b[box->start]);
            if (infeVersion >= 2) {
                const int itemId = u16(b, box->start + 4, false);
                if (b.mid(box->start + 8, 4) == "Exif")
                    return itemId;
            }
        }
        p = box->end;
    }
    return std::nullopt;
}

std::optional<quint64> readSizedUInt(const QByteArray &b, int pos, int size, int limit)
{
    if (size == 0)
        return 0;
    if (size < 0 || size > 8 || pos < 0 || pos + size > limit)
        return std::nullopt;
    quint64 value = 0;
    for (int i = 0; i < size; ++i)
        value = (value << 8) | static_cast<unsigned char>(b[pos + i]);
    return value;
}

struct HeicExtent {
    qint64 offset = 0;
    qint64 length = 0;
};

std::optional<HeicExtent> heicItemExtent(const QByteArray &b, int start, int end, int itemId)
{
    if (start + 8 > end)
        return std::nullopt;
    const int version = static_cast<unsigned char>(b[start]);
    int p = start + 4;
    const int sizes = static_cast<unsigned char>(b[p]);
    const int sizes2 = static_cast<unsigned char>(b[p + 1]);
    p += 2;
    const int offsetSize = sizes >> 4;
    const int lengthSize = sizes & 0x0F;
    const int baseOffsetSize = sizes2 >> 4;
    const int indexSize = version >= 1 ? (sizes2 & 0x0F) : 0;

    quint64 itemCount = 0;
    if (version < 2) {
        if (p + 2 > end)
            return std::nullopt;
        itemCount = u16(b, p, false);
        p += 2;
    } else {
        if (p + 4 > end)
            return std::nullopt;
        itemCount = u32(b, p, false);
        p += 4;
    }

    for (quint64 i = 0; i < itemCount && p < end; ++i) {
        quint32 id = 0;
        if (version < 2) {
            if (p + 2 > end)
                return std::nullopt;
            id = u16(b, p, false);
            p += 2;
        } else {
            if (p + 4 > end)
                return std::nullopt;
            id = u32(b, p, false);
            p += 4;
        }
        if (version >= 1) {
            if (p + 2 > end)
                return std::nullopt;
            p += 2;
        }
        if (p + 2 > end)
            return std::nullopt;
        p += 2;
        const auto baseOffset = readSizedUInt(b, p, baseOffsetSize, end);
        p += baseOffsetSize;
        if (!baseOffset || p + 2 > end)
            return std::nullopt;
        const int extentCount = u16(b, p, false);
        p += 2;
        for (int e = 0; e < extentCount && p < end; ++e) {
            if (version >= 1 && indexSize > 0) {
                if (p + indexSize > end)
                    return std::nullopt;
                p += indexSize;
            }
            const auto extentOffset = readSizedUInt(b, p, offsetSize, end);
            p += offsetSize;
            const auto extentLength = readSizedUInt(b, p, lengthSize, end);
            p += lengthSize;
            if (!extentOffset || !extentLength)
                return std::nullopt;
            if (id == quint32(itemId)) {
                const quint64 max = quint64(std::numeric_limits<qint64>::max());
                if (*baseOffset > max || *extentOffset > max - *baseOffset || *extentLength > max)
                    return std::nullopt;
                return HeicExtent{qint64(*baseOffset + *extentOffset), qint64(*extentLength)};
            }
        }
    }
    return std::nullopt;
}

struct HeicProp {
    QByteArray type;
    int width = 0;
    int height = 0;
    int rotation = 0;
};

std::optional<int> heicPrimaryItemId(const QByteArray &b, const IsoBox &meta)
{
    const int metaStart = meta.start + 4;
    const auto pitm = findIsoBox(b, metaStart, meta.end, "pitm");
    if (!pitm || pitm->start + 6 > pitm->end)
        return std::nullopt;
    const int version = static_cast<unsigned char>(b[pitm->start]);
    if (version == 0)
        return u16(b, pitm->start + 4, false);
    if (pitm->start + 8 > pitm->end)
        return std::nullopt;
    return int(u32(b, pitm->start + 4, false));
}

int heicExifOrientation(const QByteArray &b, const IsoBox &meta)
{
    const int metaStart = meta.start + 4;
    const auto iinf = findIsoBox(b, metaStart, meta.end, "iinf");
    const auto iloc = findIsoBox(b, metaStart, meta.end, "iloc");
    if (!iinf || !iloc)
        return 1;
    const auto itemId = heicExifItemId(b, iinf->start, iinf->end);
    if (!itemId)
        return 1;
    const auto extent = heicItemExtent(b, iloc->start, iloc->end, *itemId);
    if (!extent)
        return 1;
    if (extent->offset < 0 || extent->length <= 0 || extent->offset > qint64(b.size()) ||
        extent->length > qint64(b.size()) - extent->offset)
        return 1;
    const QByteArray payload = b.mid(int(extent->offset), int(qMin<qint64>(extent->length, 262144)));
    const int tiff = findTiffHeader(payload);
    return tiff < 0 ? 1 : tiffOrientation(payload, tiff);
}

struct RawTiffEntry {
    int tag = 0;
    int type = 0;
    quint32 count = 0;
    int valuePos = 0;
};

bool isRawTiffHeader(const QByteArray &b, bool &little)
{
    if (b.size() < 8)
        return false;
    if (b[0] == 'I' && b[1] == 'I')
        little = true;
    else if (b[0] == 'M' && b[1] == 'M')
        little = false;
    else
        return false;
    const int magic = u16(b, 2, little);
    return magic == 0x002A || magic == 0x4F52 || magic == 0x5352;
}

QVector<RawTiffEntry> rawTiffIfd(const QByteArray &b, quint32 offset, bool little)
{
    QVector<RawTiffEntry> out;
    if (offset < 8 || qint64(offset) + 2 > b.size())
        return out;
    const int ifd = static_cast<int>(offset);
    const int count = u16(b, ifd, little);
    int p = ifd + 2;
    for (int i = 0; i < count && p + 12 <= b.size(); i++, p += 12)
        out.push_back({u16(b, p, little), u16(b, p + 2, little), u32(b, p + 4, little), p + 8});
    return out;
}

std::optional<quint32> rawTiffEntryUInt(const QByteArray &b, const RawTiffEntry &e, bool little)
{
    if (e.count != 1)
        return std::nullopt;
    if (e.type == 3) {
        const int value = u16(b, e.valuePos, little);
        return value < 0 ? std::nullopt : std::optional<quint32>(quint32(value));
    }
    if (e.type == 4 && e.valuePos + 4 <= b.size())
        return u32(b, e.valuePos, little);
    return std::nullopt;
}

Dimensions checkedDimensions(quint32 width, quint32 height)
{
    if (width == 0 || height == 0 ||
        width > quint32(std::numeric_limits<int>::max()) ||
        height > quint32(std::numeric_limits<int>::max()))
        return {};
    return {int(width), int(height)};
}

Dimensions rawTiffIfdDimensions(const QByteArray &b, const QVector<RawTiffEntry> &entries,
                               bool little)
{
    std::optional<quint32> width, height;
    for (const RawTiffEntry &e : entries) {
        if (e.tag == 0x0100 && !width)
            width = rawTiffEntryUInt(b, e, little);
        else if (e.tag == 0x0101 && !height)
            height = rawTiffEntryUInt(b, e, little);
    }
    if (!width || !height)
        return {};
    return checkedDimensions(*width, *height);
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

namespace {

std::optional<qint64> heicDateFromHeader(QFile &file, qint64 fileSize, const QByteArray &header)
{
    if (!isHeic(header))
        return std::nullopt;

    const auto meta = findIsoBox(header, 0, header.size(), "meta");
    if (!meta)
        return std::nullopt;
    const int metaStart = meta->start + 4;
    if (metaStart > meta->end)
        return std::nullopt;
    const auto iinf = findIsoBox(header, metaStart, meta->end, "iinf");
    const auto iloc = findIsoBox(header, metaStart, meta->end, "iloc");
    if (!iinf || !iloc)
        return std::nullopt;
    const auto itemId = heicExifItemId(header, iinf->start, iinf->end);
    if (!itemId)
        return std::nullopt;
    const auto extent = heicItemExtent(header, iloc->start, iloc->end, *itemId);
    if (!extent)
        return std::nullopt;
    const qint64 offset = extent->offset;
    const qint64 length = extent->length;
    if (offset < 0 || length <= 0 || offset > fileSize || length > fileSize - offset)
        return std::nullopt;

    QByteArray payload;
    if (offset <= header.size() && length <= header.size() - offset)
        payload = header.mid(int(offset), int(length));
    else if (file.seek(offset))
        payload = file.read(qMin<qint64>(length, 262144));
    else
        return std::nullopt;

    const int tiff = findTiffHeader(payload);
    if (tiff < 0)
        return std::nullopt;
    return parseTiffDate(payload, tiff);
}

} // namespace

std::optional<qint64> readHeicDate(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    const qint64 fileSize = file.size();
    if (fileSize < 12)
        return std::nullopt;
    const QByteArray header = file.read(qMin<qint64>(fileSize, 1024 * 1024));
    return heicDateFromHeader(file, fileSize, header);
}

std::optional<qint64> readDateTaken(const QString &path)
{
    const QByteArray header = readPrefix(path, 65536);
    if (header.isEmpty())
        return std::nullopt;
    if (isJpeg(header))
        return parseJpegDate(header);
    if (isHeic(header))
        return readHeicDate(path);
    return std::nullopt;
}

int parseOrientation(const QByteArray &b, int start, int length)
{
    if (length < 14 || start < 0 || start + 14 > b.size() || !hasExifHeader(b, start))
        return 1;
    return tiffOrientation(b, start + 6);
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

Dimensions dimensionsFromHeic(const QByteArray &header)
{
    if (!isHeic(header))
        return {};
    const auto meta = findIsoBox(header, 0, header.size(), "meta");
    if (!meta || meta->start + 4 > meta->end)
        return {};
    const int metaStart = meta->start + 4;
    const auto iprp = findIsoBox(header, metaStart, meta->end, "iprp");
    if (!iprp)
        return {};
    const auto ipco = findIsoBox(header, iprp->start, iprp->end, "ipco");
    if (!ipco)
        return {};

    QVector<HeicProp> props;
    int pos = ipco->start;
    while (pos < ipco->end) {
        const auto box = nextIsoBox(header, pos, ipco->end);
        if (!box)
            break;
        HeicProp prop;
        prop.type = box->type;
        if (box->type == "ispe" && box->start + 12 <= box->end) {
            const quint32 w = u32(header, box->start + 4, false);
            const quint32 h = u32(header, box->start + 8, false);
            if (w > 0 && h > 0 && w <= quint32(std::numeric_limits<int>::max()) &&
                h <= quint32(std::numeric_limits<int>::max())) {
                prop.width = int(w);
                prop.height = int(h);
            }
        } else if (box->type == "irot" && box->start < box->end) {
            prop.rotation = static_cast<unsigned char>(header[box->start]) & 0x03;
        }
        props.push_back(prop);
        pos = box->end;
    }

    const auto primaryId = heicPrimaryItemId(header, *meta);
    QVector<int> associated;
    const auto ipma = findIsoBox(header, iprp->start, iprp->end, "ipma");
    if (ipma && ipma->start + 8 <= ipma->end) {
        const int version = static_cast<unsigned char>(header[ipma->start]);
        const int flags = (static_cast<unsigned char>(header[ipma->start + 1]) << 16) |
                          (static_cast<unsigned char>(header[ipma->start + 2]) << 8) |
                          static_cast<unsigned char>(header[ipma->start + 3]);
        int p = ipma->start + 4;
        const quint32 count = u32(header, p, false);
        p += 4;
        for (quint32 i = 0; i < count && p < ipma->end; ++i) {
            int id = 0;
            if (version < 1) {
                if (p + 2 > ipma->end)
                    break;
                id = u16(header, p, false);
                p += 2;
            } else {
                if (p + 4 > ipma->end)
                    break;
                id = int(u32(header, p, false));
                p += 4;
            }
            if (p >= ipma->end)
                break;
            const int assocCount = static_cast<unsigned char>(header[p++]);
            QVector<int> itemProps;
            bool truncated = false;
            for (int a = 0; a < assocCount; ++a) {
                if (flags & 1) {
                    if (p + 2 > ipma->end) {
                        truncated = true;
                        break;
                    }
                    itemProps.push_back(u16(header, p, false) & 0x7FFF);
                    p += 2;
                } else {
                    if (p + 1 > ipma->end) {
                        truncated = true;
                        break;
                    }
                    itemProps.push_back(static_cast<unsigned char>(header[p++]) & 0x7F);
                }
            }
            if (truncated)
                break;
            const bool isFirst = i == 0;
            if ((primaryId && id == *primaryId) || (!primaryId && isFirst)) {
                associated = itemProps;
                break;
            }
        }
    }

    const auto findProp = [&](int index) -> const HeicProp * {
        return index >= 1 && index <= props.size() ? &props[index - 1] : nullptr;
    };
    const HeicProp *ispe = nullptr;
    const HeicProp *rotation = nullptr;
    const auto pickProp = [&](int index) {
        const HeicProp *prop = findProp(index);
        if (!prop)
            return;
        if (!ispe && prop->type == "ispe" && prop->width > 0 && prop->height > 0)
            ispe = prop;
        if (!rotation && prop->type == "irot")
            rotation = prop;
    };
    if (associated.isEmpty()) {
        // No ipma link for the primary item: use the first ispe/irot in ipco.
        for (int i = 1; i <= props.size(); ++i)
            pickProp(i);
    } else {
        for (int index : associated)
            pickProp(index);
    }
    if (!ispe)
        return {};

    Dimensions dims{ispe->width, ispe->height};
    const int exifOrientation = heicExifOrientation(header, *meta);
    if ((exifOrientation >= 5 && exifOrientation <= 8) ||
        (rotation && rotation->rotation % 2 == 1))
        std::swap(dims.width, dims.height);
    return dims;
}

Dimensions dimensionsFromTiffRaw(const QByteArray &header)
{
    bool little = false;
    if (!isRawTiffHeader(header, little))
        return {};
    const QVector<RawTiffEntry> ifd0 = rawTiffIfd(header, u32(header, 4, little), little);
    if (ifd0.isEmpty())
        return {};

    Dimensions best;
    const auto consider = [&best](Dimensions dims) {
        if (dims.isValid() && qint64(dims.width) * dims.height >
                                   qint64(best.width) * best.height)
            best = dims;
    };
    consider(rawTiffIfdDimensions(header, ifd0, little));

    int orientation = 1;
    for (const RawTiffEntry &e : ifd0) {
        if (e.tag == 0x0112) {
            if (const auto value = rawTiffEntryUInt(header, e, little)) {
                if (*value >= 1 && *value <= 8)
                    orientation = int(*value);
            }
        } else if (e.tag == 0x8769) {
            if (const auto offset = rawTiffEntryUInt(header, e, little)) {
                const QVector<RawTiffEntry> exif = rawTiffIfd(header, *offset, little);
                std::optional<quint32> w, h;
                for (const RawTiffEntry &x : exif) {
                    if (x.tag == 0xA002)
                        w = rawTiffEntryUInt(header, x, little);
                    else if (x.tag == 0xA003)
                        h = rawTiffEntryUInt(header, x, little);
                }
                if (w && h)
                    consider(checkedDimensions(*w, *h));
            }
        } else if (e.tag == 0x014A) {
            if (e.count == 1) {
                const quint32 subOffset = u32(header, e.valuePos, little);
                consider(rawTiffIfdDimensions(header, rawTiffIfd(header, subOffset, little),
                                              little));
                continue;
            }
            if (e.valuePos < 0 || e.valuePos + 4 > header.size())
                continue;
            const quint32 arrayOffset = u32(header, e.valuePos, little);
            const quint32 subCount = qMin<quint32>(e.count, 8);
            for (quint32 i = 0; i < subCount; ++i) {
                const qint64 entryPos = qint64(arrayOffset) + qint64(i) * 4;
                if (entryPos < 0 || entryPos + 4 > header.size())
                    break;
                const quint32 subOffset = u32(header, int(entryPos), little);
                consider(rawTiffIfdDimensions(header, rawTiffIfd(header, subOffset, little),
                                              little));
            }
        }
    }
    if (orientation >= 5 && orientation <= 8)
        std::swap(best.width, best.height);
    return best;
}

Dimensions readDimensions(const QString &path)
{
    QByteArray header = readPrefix(path, 65536);
    if (header.isEmpty())
        return {};
    if (isJpeg(header))
        return dimensionsFromJpeg(header);
    if (isHeic(header)) {
        header = readPrefix(path, 1024 * 1024);
        return dimensionsFromHeic(header);
    }
    return dimensionsFromTiffRaw(header);
}

ImageMetadata readMetadata(const QString &path)
{
    ImageMetadata out;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return out;
    const qint64 fileSize = file.size();
    if (fileSize < 4)
        return out;
    QByteArray header = file.read(qMin<qint64>(fileSize, 65536));
    if (header.isEmpty())
        return out;
    if (isJpeg(header)) {
        out.dateTakenMs = parseJpegDate(header);
        out.dimensions = dimensionsFromJpeg(header);
        const GpsParse parsed = parseJpegGpsFull(header);
        out.gps = parsed.point;
        out.gpsTruncated = parsed.truncated;
        return out;
    }
    if (isHeic(header)) {
        const qint64 prefix = qMin<qint64>(fileSize, 1024 * 1024);
        if (prefix > header.size())
            header.append(file.read(prefix - header.size()));
        out.dimensions = dimensionsFromHeic(header);
        out.dateTakenMs = heicDateFromHeader(file, fileSize, header);
        return out;
    }
    out.dimensions = dimensionsFromTiffRaw(header);
    return out;
}

std::optional<GeoPoint> parseJpegGps(const QByteArray &header)
{
    return parseJpegGpsFull(header).point;
}

std::optional<GeoPoint> readGps(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    const qint64 fileSize = file.size();
    if (fileSize < 12)
        return std::nullopt;
    QByteArray header = file.read(qMin<qint64>(fileSize, 65536));
    if (header.isEmpty() || !isJpeg(header))
        return std::nullopt;
    GpsParse parsed = parseJpegGpsFull(header);
    if (parsed.point)
        return parsed.point;
    if (parsed.truncated && fileSize > header.size()) {
        if (!file.seek(0))
            return std::nullopt;
        header = file.read(qMin<qint64>(fileSize, 262144));
        parsed = parseJpegGpsFull(header);
    }
    return parsed.point;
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
