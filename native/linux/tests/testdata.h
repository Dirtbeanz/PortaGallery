#pragma once

#include <QByteArray>
#include <QImage>
#include <QBuffer>

/** Small builders for test images. Shared by the Linux Qt tests. */
namespace TestData {

inline void put16(QByteArray &b, int v)
{
    b.append(char(v & 0xFF));
    b.append(char((v >> 8) & 0xFF));
}

inline void put32(QByteArray &b, quint32 v)
{
    b.append(char(v & 0xFF));
    b.append(char((v >> 8) & 0xFF));
    b.append(char((v >> 16) & 0xFF));
    b.append(char((v >> 24) & 0xFF));
}

inline QByteArray dateField(const char *text)
{
    QByteArray out(text);
    out.resize(20, '\0');
    return out;
}

struct ExifSpec {
    QByteArray original;     // "YYYY:MM:DD HH:MM:SS"
    QByteArray digitized;
    QByteArray modification;
    int orientation = 1;
    QByteArray embeddedThumbnail;
};

/** Builds a little-endian TIFF/EXIF block with optional IFD1 thumbnail. */
inline QByteArray buildTiff(const ExifSpec &spec)
{
    const bool hasExif = !spec.original.isEmpty() || !spec.digitized.isEmpty();
    const bool hasThumb = !spec.embeddedThumbnail.isEmpty();
    int n0 = 0;
    if (spec.orientation != 1)
        n0++;
    if (!spec.modification.isEmpty())
        n0++;
    if (hasExif)
        n0++;
    int ne = 0;
    if (!spec.original.isEmpty())
        ne++;
    if (!spec.digitized.isEmpty())
        ne++;

    const int ifd0 = 8;
    const int ifd0End = ifd0 + 2 + 12 * n0 + 4;
    const int ifd1 = ifd0End;
    const int ifd1End = hasThumb ? ifd1 + 2 + 12 * 2 + 4 : ifd0End;
    const int exifIfd = ifd1End;
    const int exifEnd = hasExif ? exifIfd + 2 + 12 * ne + 4 : exifIfd;

    int strPos = exifEnd;
    const int modOff = spec.modification.isEmpty() ? -1 : strPos;
    if (!spec.modification.isEmpty())
        strPos += 20;
    const int origOff = spec.original.isEmpty() ? -1 : strPos;
    if (!spec.original.isEmpty())
        strPos += 20;
    const int digOff = spec.digitized.isEmpty() ? -1 : strPos;
    if (!spec.digitized.isEmpty())
        strPos += 20;
    const int thumbOff = hasThumb ? strPos : -1;

    QByteArray t;
    t.append("II");
    put16(t, 42);
    put32(t, ifd0);

    // IFD0
    put16(t, n0);
    if (spec.orientation != 1) {
        put16(t, 0x0112);
        put16(t, 3);
        put32(t, 1);
        put16(t, spec.orientation);
        put16(t, 0);
    }
    if (!spec.modification.isEmpty()) {
        put16(t, 0x0132);
        put16(t, 2);
        put32(t, 20);
        put32(t, quint32(modOff));
    }
    if (hasExif) {
        put16(t, 0x8769);
        put16(t, 4);
        put32(t, 1);
        put32(t, quint32(exifIfd));
    }
    put32(t, hasThumb ? quint32(ifd1) : 0);

    // IFD1 (thumbnail)
    if (hasThumb) {
        put16(t, 2);
        put16(t, 0x0201);
        put16(t, 4);
        put32(t, 1);
        put32(t, quint32(thumbOff));
        put16(t, 0x0202);
        put16(t, 4);
        put32(t, 1);
        put32(t, quint32(spec.embeddedThumbnail.size()));
        put32(t, 0);
    }

    // Exif IFD
    if (hasExif) {
        put16(t, ne);
        if (!spec.original.isEmpty()) {
            put16(t, 0x9003);
            put16(t, 2);
            put32(t, 20);
            put32(t, quint32(origOff));
        }
        if (!spec.digitized.isEmpty()) {
            put16(t, 0x9004);
            put16(t, 2);
            put32(t, 20);
            put32(t, quint32(digOff));
        }
        put32(t, 0);
    }

    if (!spec.modification.isEmpty())
        t.append(dateField(spec.modification.constData()));
    if (!spec.original.isEmpty())
        t.append(dateField(spec.original.constData()));
    if (!spec.digitized.isEmpty())
        t.append(dateField(spec.digitized.constData()));
    if (hasThumb)
        t.append(spec.embeddedThumbnail);
    Q_ASSERT(t.size() == strPos + spec.embeddedThumbnail.size());
    return t;
}

/** Builds a JPEG header: SOI, optional APP1 Exif, SOF0, EOI. */
inline QByteArray buildJpegHeader(const QByteArray &tiff, int width, int height)
{
    QByteArray j;
    j.append(char(0xFF));
    j.append(char(0xD8));
    if (!tiff.isEmpty()) {
        const QByteArray payload = QByteArray("Exif\0\0", 6) + tiff;
        j.append(char(0xFF));
        j.append(char(0xE1));
        const int len = payload.size() + 2;
        j.append(char((len >> 8) & 0xFF));
        j.append(char(len & 0xFF));
        j.append(payload);
    }
    // SOF0: length 11, precision 8, height, width, 1 component.
    j.append(char(0xFF));
    j.append(char(0xC0));
    j.append(char(0));
    j.append(char(11));
    j.append(char(8));
    j.append(char((height >> 8) & 0xFF));
    j.append(char(height & 0xFF));
    j.append(char((width >> 8) & 0xFF));
    j.append(char(width & 0xFF));
    j.append(char(1));
    j.append(char(1));
    j.append(char(0x11));
    j.append(char(0));
    j.append(char(0xFF));
    j.append(char(0xD9));
    return j;
}

inline QByteArray encodeJpeg(const QImage &image, int quality = 85)
{
    QByteArray out;
    QBuffer buffer(&out);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "JPEG", quality);
    return out;
}

inline QByteArray solidJpeg(int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(QColor(120, 160, 200));
    return encodeJpeg(image);
}

} // namespace TestData
