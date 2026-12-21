#include "photoinfo.h"

#include "exif.h"
#include "mediatypes.h"
#include "videodate.h"

#include <QPair>
#include <QVector>
#include <climits>
#include <cmath>

namespace {

int typeSize(int type)
{
    switch (type) {
    case 1: case 2: case 6: case 7: return 1;
    case 3: case 8: return 2;
    case 4: case 9: case 11: return 4;
    case 5: case 10: case 12: return 8;
    default: return 1;
    }
}

struct Entry {
    int tag = 0;
    int type = 0;
    quint32 count = 0;
    int valuePos = 0;
};

class Tiff {
public:
    Tiff(const QByteArray &bytes, int base, bool little)
        : m_b(bytes), m_base(base), m_little(little) {}

    QVector<Entry> entries(quint32 offset) const
    {
        QVector<Entry> out;
        const qint64 start = qint64(m_base) + offset;
        if (offset > quint32(INT_MAX) || start < 0 || start + 2 > m_b.size())
            return out;
        const int ifd = static_cast<int>(start);
        const int count = u16(ifd);
        int pos = ifd + 2;
        for (int i = 0; i < count && pos + 12 <= m_b.size(); i++, pos += 12) {
            out.push_back({u16(pos), u16(pos + 2), u32(pos + 4), pos + 8});
        }
        return out;
    }

    QString ascii(const Entry &e) const
    {
        if (e.type != 2)
            return {};
        const int pos = dataStart(e);
        if (pos < 0)
            return {};
        const int end = qMin<int>(pos + int(e.count), m_b.size());
        int len = 0;
        while (pos + len < end && m_b[pos + len] != '\0')
            len++;
        return QString::fromLatin1(m_b.constData() + pos, len).trimmed();
    }

    std::optional<quint32> uintValue(const Entry &e) const
    {
        const int pos = dataStart(e);
        if (pos < 0)
            return std::nullopt;
        if (e.type == 3)
            return quint32(u16(pos));
        if (e.type == 4)
            return u32(pos);
        return std::nullopt;
    }

    QVector<QPair<qint64, qint64>> rationals(const Entry &e) const
    {
        QVector<QPair<qint64, qint64>> out;
        if (e.type != 5 && e.type != 10)
            return out;
        const int pos = dataStart(e);
        if (pos < 0)
            return out;
        int p = pos;
        for (quint32 i = 0; i < e.count; i++, p += 8) {
            if (p + 8 > m_b.size())
                return {};
            const qint64 n = u32(p);
            const qint64 d = u32(p + 4);
            if (d != 0)
                out.push_back({n, d});
        }
        return out;
    }

private:
    int dataStart(const Entry &e) const
    {
        const qint64 size = qint64(typeSize(e.type)) * e.count;
        if (size <= 4)
            return e.valuePos;
        const qint64 start = qint64(m_base) + u32(e.valuePos);
        if (start < 0 || start >= m_b.size())
            return -1;
        return static_cast<int>(start);
    }

    int u16(int pos) const
    {
        if (pos < 0 || pos + 2 > m_b.size())
            return 0;
        const auto *p = reinterpret_cast<const unsigned char *>(m_b.constData() + pos);
        return m_little ? (p[0] | (p[1] << 8)) : ((p[0] << 8) | p[1]);
    }

    quint32 u32(int pos) const
    {
        if (pos < 0 || pos + 4 > m_b.size())
            return 0;
        const auto *p = reinterpret_cast<const unsigned char *>(m_b.constData() + pos);
        if (m_little)
            return p[0] | (p[1] << 8) | (p[2] << 16) | (quint32(p[3]) << 24);
        return (quint32(p[0]) << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
    }

    const QByteArray &m_b;
    int m_base;
    bool m_little;
};

QString formatDecimal(double value, int decimals)
{
    QString s = QString::number(value, 'f', decimals);
    while (s.endsWith('0'))
        s.chop(1);
    if (s.endsWith('.'))
        s.chop(1);
    return s;
}

QString formatAperture(qint64 num, qint64 den)
{
    if (den == 0 || num <= 0)
        return {};
    return QStringLiteral("f/") + formatDecimal(double(num) / double(den), 1);
}

QString formatShutter(qint64 num, qint64 den)
{
    if (den == 0 || num <= 0)
        return {};
    const double seconds = double(num) / double(den);
    if (seconds < 1.0)
        return QStringLiteral("1/%1 s").arg(qRound64(double(den) / double(num)));
    return formatDecimal(seconds, 1) + QStringLiteral(" s");
}

QString formatFocal(qint64 num, qint64 den)
{
    if (den == 0 || num <= 0)
        return {};
    return formatDecimal(double(num) / double(den), 1) + QStringLiteral(" mm");
}

double dms(const QVector<QPair<qint64, qint64>> &parts, const QString &ref)
{
    if (parts.size() < 3)
        return NAN;
    double value = 0.0;
    double divisor = 1.0;
    for (int i = 0; i < 3; i++) {
        value += (double(parts[i].first) / double(parts[i].second)) / divisor;
        divisor *= 60.0;
    }
    const QString r = ref.trimmed().toUpper();
    if (r.startsWith('S') || r.startsWith('W'))
        value = -value;
    return value;
}

const Entry *findEntry(const QVector<Entry> &list, int tag)
{
    for (const Entry &e : list)
        if (e.tag == tag)
            return &e;
    return nullptr;
}

} // namespace

namespace PhotoInfo {

PhotoMetadata read(const QString &path)
{
    PhotoMetadata meta;
    if (MediaTypes::isVideoPath(path)) {
        meta.dateTakenMs = VideoDate::readDateTaken(path);
        return meta;
    }
    const QByteArray header = Exif::readPrefix(path, 262144);
    if (header.isEmpty())
        return meta;
    if (!Exif::isJpeg(header)) {
        if (Exif::isHeic(header))
            meta.dateTakenMs = Exif::readHeicDate(path);
        const Dimensions dims = Exif::readDimensions(path);
        meta.width = dims.width;
        meta.height = dims.height;
        return meta;
    }

    const Dimensions dims = Exif::readDimensions(path);
    meta.width = dims.width;
    meta.height = dims.height;
    meta.dateTakenMs = Exif::parseJpegDate(header);

    int off = 2;
    int tiff = -1;
    while (off + 4 <= header.size()) {
        if (static_cast<unsigned char>(header[off]) != 0xFF)
            break;
        const int marker = static_cast<unsigned char>(header[off + 1]);
        if (marker == 0xDA || marker == 0xD9)
            break;
        if (marker == 0xD8 || (marker >= 0xD0 && marker <= 0xD7)) {
            off += 2;
            continue;
        }
        const int segLen = (static_cast<unsigned char>(header[off + 2]) << 8) |
                           static_cast<unsigned char>(header[off + 3]);
        if (segLen < 2 || off + 2 + segLen > header.size())
            break;
        const int dataStart = off + 4;
        if (marker == 0xE1 && segLen >= 8 && header.mid(dataStart, 6) == QByteArray("Exif\0\0", 6)) {
            tiff = dataStart + 6;
            break;
        }
        off += 2 + segLen;
    }
    if (tiff < 0 || tiff + 8 > header.size())
        return meta;

    const bool little = header[tiff] == 'I';
    const auto u16 = [&](int pos) {
        const auto *p = reinterpret_cast<const unsigned char *>(header.constData() + pos);
        return little ? (p[0] | (p[1] << 8)) : ((p[0] << 8) | p[1]);
    };
    const auto u32 = [&](int pos) {
        const auto *p = reinterpret_cast<const unsigned char *>(header.constData() + pos);
        if (little)
            return p[0] | (p[1] << 8) | (p[2] << 16) | (quint32(p[3]) << 24);
        return (quint32(p[0]) << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
    };
    if (u16(tiff + 2) != 0x002A)
        return meta;
    const Tiff reader(header, tiff, little);
    const QVector<Entry> ifd0 = reader.entries(u32(tiff + 4));
    const auto subIfd = [&](int ptrTag) {
        if (const Entry *e = findEntry(ifd0, ptrTag)) {
            if (auto offset = reader.uintValue(*e))
                return reader.entries(*offset);
        }
        return QVector<Entry>();
    };
    const QVector<Entry> exif = subIfd(0x8769);
    const QVector<Entry> gps = subIfd(0x8825);

    if (const Entry *e = findEntry(ifd0, 0x010F))
        meta.cameraMake = reader.ascii(*e);
    if (const Entry *e = findEntry(ifd0, 0x0110))
        meta.cameraModel = reader.ascii(*e);
    if (const Entry *e = findEntry(exif, 0x8827)) {
        if (auto iso = reader.uintValue(*e))
            meta.iso = QString::number(*iso);
    }
    if (const Entry *e = findEntry(exif, 0x829D)) {
        const auto r = reader.rationals(*e);
        if (!r.isEmpty())
            meta.aperture = formatAperture(r[0].first, r[0].second);
    }
    if (const Entry *e = findEntry(exif, 0x829A)) {
        const auto r = reader.rationals(*e);
        if (!r.isEmpty())
            meta.shutterSpeed = formatShutter(r[0].first, r[0].second);
    }
    if (const Entry *e = findEntry(exif, 0x920A)) {
        const auto r = reader.rationals(*e);
        if (!r.isEmpty())
            meta.focalLength = formatFocal(r[0].first, r[0].second);
    }

    const Entry *latEntry = findEntry(gps, 0x0002);
    const Entry *lonEntry = findEntry(gps, 0x0004);
    if (latEntry && lonEntry) {
        const QString latRef = findEntry(gps, 0x0001) ? reader.ascii(*findEntry(gps, 0x0001)) : QString();
        const QString lonRef = findEntry(gps, 0x0003) ? reader.ascii(*findEntry(gps, 0x0003)) : QString();
        const double lat = dms(reader.rationals(*latEntry), latRef);
        const double lon = dms(reader.rationals(*lonEntry), lonRef);
        if (std::isfinite(lat) && std::isfinite(lon) && lat >= -90.0 && lat <= 90.0 &&
            lon >= -180.0 && lon <= 180.0 && !(lat == 0.0 && lon == 0.0)) {
            meta.gpsLatitude = lat;
            meta.gpsLongitude = lon;
        }
    }
    return meta;
}

} // namespace PhotoInfo
