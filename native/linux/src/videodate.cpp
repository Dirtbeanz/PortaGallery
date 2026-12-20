#include "videodate.h"

#include <QDateTime>
#include <QFile>

namespace {

constexpr qint64 WindowBytes = 262144;
constexpr qint64 EpochOffset1904 = 2082844800LL;

quint32 u32be(const QByteArray &b, int pos)
{
    const auto *p = reinterpret_cast<const unsigned char *>(b.constData() + pos);
    return (quint32(p[0]) << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

std::optional<qint64> parseWindow(const QByteArray &b)
{
    for (int i = 0; i + 20 <= b.size(); ++i) {
        if (b[i] != 'm' || b[i + 1] != 'v' || b[i + 2] != 'h' || b[i + 3] != 'd')
            continue;
        const int version = static_cast<unsigned char>(b[i + 4]);
        quint64 seconds = 0;
        if (version == 1) {
            const quint32 high = u32be(b, i + 8);
            const quint32 low = u32be(b, i + 12);
            if (high != 0)
                continue;
            seconds = low;
        } else {
            seconds = u32be(b, i + 8);
        }
        const qint64 unixSecs = qint64(seconds) - EpochOffset1904;
        if (unixSecs <= 0)
            continue;
        const int year = QDateTime::fromMSecsSinceEpoch(unixSecs * 1000).date().year();
        if (year < 1990 || year > 2100)
            continue;
        return unixSecs * 1000;
    }
    return std::nullopt;
}

} // namespace

namespace VideoDate {

std::optional<qint64> parseCreationTime(const QByteArray &window)
{
    return parseWindow(window);
}

std::optional<qint64> readDateTaken(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    const qint64 length = file.size();
    if (length <= 0)
        return std::nullopt;
    const QByteArray head = file.read(qMin(length, WindowBytes));
    if (const auto date = parseWindow(head))
        return date;
    if (length > WindowBytes && file.seek(length - WindowBytes)) {
        const QByteArray tail = file.read(WindowBytes);
        return parseWindow(tail);
    }
    return std::nullopt;
}

} // namespace VideoDate
