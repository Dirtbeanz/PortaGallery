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

inline void put16Be(QByteArray &b, int v)
{
    b.append(char((v >> 8) & 0xFF));
    b.append(char(v & 0xFF));
}

inline void put32Be(QByteArray &b, quint32 v)
{
    b.append(char((v >> 24) & 0xFF));
    b.append(char((v >> 16) & 0xFF));
    b.append(char((v >> 8) & 0xFF));
    b.append(char(v & 0xFF));
}

inline QByteArray box(const QByteArray &type, const QByteArray &payload)
{
    QByteArray out;
    put32Be(out, quint32(8 + payload.size()));
    out.append(type);
    out.append(payload);
    return out;
}

inline constexpr quint64 Mp4EpochOffset = 2082844800ULL;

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

struct HeicSizeSpec {
    int width = 0;          // primary ispe width (0 = no iprp)
    int height = 0;
    int orientation = 1;    // EXIF orientation in the Exif item
    int irot = -1;          // irot angle 0..3 (-1 = none)
    int decoyWidth = 0;     // first ispe not linked to the primary item
    int decoyHeight = 0;
    int extraPad = 0;
    const char *date = nullptr; // optional DateTimeOriginal
};

/** Minimal HEIC container with meta/iprp/ispe, pitm/ipma, and an Exif item. */
inline QByteArray heicWithSize(const HeicSizeSpec &s)
{
    const bool hasExifItem = s.date != nullptr || s.orientation != 1;
    const bool hasSize = s.width > 0 && s.height > 0;
    const int exifId = 1;
    const int imageId = hasExifItem ? 2 : 1;

    QByteArray exifItem;
    if (hasExifItem) {
        ExifSpec spec;
        if (s.date)
            spec.original = s.date;
        spec.orientation = s.orientation;
        put32Be(exifItem, 6);
        exifItem.append(buildTiff(spec));
    }

    QByteArray ftypBody("heic");
    ftypBody.append(QByteArray(4, '\0'));
    ftypBody.append("mif1");
    const QByteArray ftyp = box("ftyp", ftypBody);

    QByteArray pitm;
    QByteArray iprp;
    if (hasSize) {
        QByteArray pitmBody(4, '\0');
        put16Be(pitmBody, imageId);
        pitm = box("pitm", pitmBody);

        QByteArray ipcoBody;
        int nextIndex = 1;
        if (s.decoyWidth > 0 && s.decoyHeight > 0) {
            QByteArray body(4, '\0');
            put32Be(body, quint32(s.decoyWidth));
            put32Be(body, quint32(s.decoyHeight));
            ipcoBody.append(box("ispe", body));
            nextIndex++;
        }
        const int irotIndex = s.irot >= 0 ? nextIndex++ : 0;
        if (s.irot >= 0)
            ipcoBody.append(box("irot", QByteArray(1, char(s.irot & 3))));
        const int ispeIndex = nextIndex;
        QByteArray ispeBody(4, '\0');
        put32Be(ispeBody, quint32(s.width));
        put32Be(ispeBody, quint32(s.height));
        ipcoBody.append(box("ispe", ispeBody));

        QByteArray ipmaBody(4, '\0');
        put32Be(ipmaBody, 1);
        put16Be(ipmaBody, imageId);
        ipmaBody.append(char(irotIndex > 0 ? 2 : 1));
        if (irotIndex > 0)
            ipmaBody.append(char(irotIndex));
        ipmaBody.append(char(ispeIndex));
        iprp = box("iprp", box("ipco", ipcoBody) + box("ipma", ipmaBody));
    }

    const auto infe = [](int id, const QByteArray &type) {
        QByteArray body(4, '\0');
        body[0] = char(2);
        put16Be(body, id);
        put16Be(body, 0);
        body.append(type);
        body.append(char(0));
        return box("infe", body);
    };
    QByteArray iinfBody(4, '\0');
    const int itemCount = (hasSize ? 1 : 0) + (hasExifItem ? 1 : 0);
    put16Be(iinfBody, itemCount);
    if (hasSize)
        iinfBody.append(infe(imageId, "hvc1"));
    if (hasExifItem)
        iinfBody.append(infe(exifId, "Exif"));
    const QByteArray iinf = box("iinf", iinfBody);

    const QByteArray pad = s.extraPad > 0 ? box("free", QByteArray(s.extraPad, '\0')) : QByteArray();
    const int ilocSize = 8 + 4 + 2 + 2 + (hasExifItem ? 18 : 0);
    const int metaSize = 8 + 4 + pitm.size() + iinf.size() + ilocSize + iprp.size();
    const quint32 exifItemOffset = quint32(ftyp.size() + metaSize + pad.size());

    QByteArray ilocBody(4, '\0');
    ilocBody.append(char(0x44));
    ilocBody.append(char(0x40));
    put16Be(ilocBody, hasExifItem ? 1 : 0);
    if (hasExifItem) {
        put16Be(ilocBody, exifId);
        put16Be(ilocBody, 0);
        put32Be(ilocBody, exifItemOffset);
        put16Be(ilocBody, 1);
        put32Be(ilocBody, 0);
        put32Be(ilocBody, quint32(exifItem.size()));
    }
    const QByteArray iloc = box("iloc", ilocBody);

    QByteArray metaBody(4, '\0');
    metaBody.append(pitm);
    metaBody.append(iinf);
    metaBody.append(iloc);
    metaBody.append(iprp);
    const QByteArray meta = box("meta", metaBody);
    Q_ASSERT(ftyp.size() + meta.size() + pad.size() == int(exifItemOffset));
    return ftyp + meta + pad + exifItem;
}

/** Minimal HEIC container with a meta/iinf/iloc Exif item. */
inline QByteArray heicWithExifDate(const char *date, int extraPad = 0)
{
    HeicSizeSpec spec;
    spec.date = date;
    spec.extraPad = extraPad;
    return heicWithSize(spec);
}

struct RawTiffSpec {
    int width = 0;          // IFD0 ImageWidth/ImageLength (0 = omit)
    int height = 0;
    int orientation = 1;
    int subWidth = 0;       // SubIFD dimensions (0 = none)
    int subHeight = 0;
    int exifWidth = 0;      // Exif IFD PixelXDimension/PixelYDimension (0 = none)
    int exifHeight = 0;
    bool bigEndian = false;
    bool orfMagic = false;
};

/** Minimal TIFF-based RAW header with optional SubIFD and Exif dimension tags. */
inline QByteArray rawTiffWithDimensions(const RawTiffSpec &s)
{
    const bool hasMain = s.width > 0 && s.height > 0;
    const bool hasSub = s.subWidth > 0 && s.subHeight > 0;
    const bool hasExif = s.exifWidth > 0 && s.exifHeight > 0;
    int n0 = 0;
    if (hasMain)
        n0 += 2;
    if (s.orientation != 1)
        n0++;
    if (hasSub)
        n0++;
    if (hasExif)
        n0++;
    const int ifd0 = 8;
    const int ifd0End = ifd0 + 2 + 12 * n0 + 4;
    const int subIfd = ifd0End;
    const int subEnd = hasSub ? subIfd + 2 + 12 * 2 + 4 : subIfd;
    const int exifIfd = subEnd;
    const int exifEnd = hasExif ? exifIfd + 2 + 12 * 2 + 4 : exifIfd;
    const bool be = s.bigEndian;
    const auto put16E = [be](QByteArray &b, int v) {
        if (be)
            put16Be(b, v);
        else
            put16(b, v);
    };
    const auto put32E = [be](QByteArray &b, quint32 v) {
        if (be)
            put32Be(b, v);
        else
            put32(b, v);
    };
    const auto entry = [&](QByteArray &b, int tag, int type, quint32 count, quint32 value) {
        put16E(b, tag);
        put16E(b, type);
        put32E(b, count);
        put32E(b, value);
    };
    const auto shortEntry = [&](QByteArray &b, int tag, int value) {
        put16E(b, tag);
        put16E(b, 3);
        put32E(b, 1);
        put16E(b, value);
        put16E(b, 0);
    };

    QByteArray t;
    t.append(be ? "MM" : "II");
    put16E(t, s.orfMagic ? 0x4F52 : 0x002A);
    put32E(t, 8);
    put16E(t, n0);
    if (hasMain) {
        entry(t, 0x0100, 4, 1, quint32(s.width));
        entry(t, 0x0101, 4, 1, quint32(s.height));
    }
    if (s.orientation != 1)
        shortEntry(t, 0x0112, s.orientation);
    if (hasSub)
        entry(t, 0x014A, 4, 1, quint32(subIfd));
    if (hasExif)
        entry(t, 0x8769, 4, 1, quint32(exifIfd));
    put32E(t, 0);
    Q_ASSERT(t.size() == ifd0End);
    if (hasSub) {
        put16E(t, 2);
        entry(t, 0x0100, 4, 1, quint32(s.subWidth));
        entry(t, 0x0101, 4, 1, quint32(s.subHeight));
        put32E(t, 0);
    }
    if (hasExif) {
        put16E(t, 2);
        entry(t, 0xA002, 4, 1, quint32(s.exifWidth));
        entry(t, 0xA003, 4, 1, quint32(s.exifHeight));
        put32E(t, 0);
    }
    Q_ASSERT(t.size() == exifEnd);
    return t;
}

/** Little-endian TIFF with a GPS IFD: Paris (N/E) or negated (S/W). */
inline QByteArray gpsTiff(bool southWest = false)
{
    const quint32 latOff = 80;
    const quint32 lonOff = 104;
    QByteArray t;
    t.append("II");
    put16(t, 42);
    put32(t, 8);
    const auto entry = [&](int tag, int type, quint32 count, quint32 value) {
        put16(t, tag);
        put16(t, type);
        put32(t, count);
        put32(t, value);
    };
    put16(t, 1);
    entry(0x8825, 4, 1, 26);
    put32(t, 0);
    put16(t, 4);
    entry(0x0001, 2, 2, southWest ? 0x53 : 0x4E);
    entry(0x0002, 5, 3, latOff);
    entry(0x0003, 2, 2, southWest ? 0x57 : 0x45);
    entry(0x0004, 5, 3, lonOff);
    put32(t, 0);
    const auto rational = [&](quint32 n, quint32 d) {
        put32(t, n);
        put32(t, d);
    };
    rational(48, 1);
    rational(51, 1);
    rational(24, 1);
    rational(2, 1);
    rational(21, 1);
    rational(8, 1);
    return t;
}

/** Minimal MP4 with an mvhd creation time (seconds since 1904 UTC). */
inline QByteArray mp4WithMvhd(quint64 creationSeconds, int version = 0, int headPad = 0)
{
    QByteArray mvhdBody;
    mvhdBody.append(char(version));
    mvhdBody.append(QByteArray(3, '\0'));
    if (version == 1) {
        put32Be(mvhdBody, quint32(creationSeconds >> 32));
        put32Be(mvhdBody, quint32(creationSeconds & 0xFFFFFFFFULL));
    } else {
        put32Be(mvhdBody, quint32(creationSeconds & 0xFFFFFFFFULL));
    }
    mvhdBody.append(QByteArray(80, '\0'));
    const QByteArray moov = box("moov", box("mvhd", mvhdBody));
    QByteArray ftypBody("isom");
    ftypBody.append(QByteArray(4, '\0'));
    QByteArray out = box("ftyp", ftypBody);
    out.append(QByteArray(headPad, '\0'));
    out.append(moov);
    return out;
}

} // namespace TestData
