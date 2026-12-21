#include "gridlayout.h"

#include <QDate>
#include <QDateTime>
#include <QMap>
#include <algorithm>
#include <cmath>

namespace {

QString pad2(int value)
{
    return QStringLiteral("%1").arg(value, 2, 10, QLatin1Char('0'));
}

const char *const kMonthNames[] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December",
};

const char *const kWeekdayNames[] = {
    "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday",
};

} // namespace

QString SortMode::label() const
{
    QString fieldLabel;
    switch (field) {
    case SortField::Name:
        fieldLabel = QStringLiteral("Name");
        break;
    case SortField::DateModified:
        fieldLabel = QStringLiteral("Date modified");
        break;
    case SortField::DateTaken:
        fieldLabel = QStringLiteral("Date taken");
        break;
    case SortField::Size:
        fieldLabel = QStringLiteral("Size");
        break;
    }
    return fieldLabel + (order == SortOrder::Ascending ? QStringLiteral(" ↑")
                                                       : QStringLiteral(" ↓"));
}

qint64 PhotoDates::effectiveDateTakenMs(const PhotoItem &photo)
{
    return photo.dateTakenMs.value_or(photo.modifiedAtMs);
}

QVector<PhotoItem> PhotoSorter::sort(const QVector<PhotoItem> &photos, const SortMode &mode)
{
    const auto compare = [&](const PhotoItem &a, const PhotoItem &b) {
        int result = 0;
        switch (mode.field) {
        case SortField::Name:
            result = QString::compare(a.name, b.name, Qt::CaseInsensitive);
            break;
        case SortField::DateModified:
            result = a.modifiedAtMs < b.modifiedAtMs ? -1 : (a.modifiedAtMs > b.modifiedAtMs ? 1 : 0);
            break;
        case SortField::DateTaken: {
            const qint64 da = PhotoDates::effectiveDateTakenMs(a);
            const qint64 db = PhotoDates::effectiveDateTakenMs(b);
            result = da < db ? -1 : (da > db ? 1 : 0);
            break;
        }
        case SortField::Size:
            result = a.sizeBytes < b.sizeBytes ? -1 : (a.sizeBytes > b.sizeBytes ? 1 : 0);
            break;
        }
        return mode.order == SortOrder::Ascending ? result < 0 : result > 0;
    };
    QVector<PhotoItem> out = photos;
    std::stable_sort(out.begin(), out.end(), compare);
    return out;
}

QString DateLabels::monthYearLabel(int year, int month)
{
    if (month < 1 || month > 12)
        return QStringLiteral("%1-%2").arg(year).arg(month);
    return QStringLiteral("%1 %2").arg(QString::fromLatin1(kMonthNames[month - 1])).arg(year);
}

QString DateLabels::daySectionLabel(int year, int month, int day)
{
    if (month < 1 || month > 12)
        return QStringLiteral("%1-%2-%3").arg(year).arg(month).arg(day);
    const QString padded = QStringLiteral("%1-%2-%3").arg(year).arg(pad2(month), pad2(day));
    const QDate date(year, month, day);
    if (!date.isValid())
        return padded;
    const QString weekday = QString::fromLatin1(kWeekdayNames[date.dayOfWeek() - 1]);
    return QStringLiteral("%1, %2 %3, %4")
        .arg(weekday, QString::fromLatin1(kMonthNames[month - 1]))
        .arg(day)
        .arg(year);
}

QString DateLabels::sectionLabel(const QString &key)
{
    const QStringList parts = key.split(QLatin1Char('-'));
    if (parts.size() == 1)
        return parts[0];
    bool ok = false;
    const int year = parts[0].toInt(&ok);
    if (!ok)
        return key;
    const int month = parts[1].toInt(&ok);
    if (!ok)
        return key;
    if (parts.size() == 2)
        return monthYearLabel(year, month);
    const int day = parts[2].toInt(&ok);
    if (!ok)
        return key;
    return daySectionLabel(year, month, day);
}

int DateGrouper::groupLevel(int zoomLevel)
{
    if (zoomLevel <= 0)
        return 0;
    if (zoomLevel == 1)
        return 1;
    return 2;
}

QString DateGrouper::dateKey(qint64 millis, int zoomLevel)
{
    const QDate date = QDateTime::fromMSecsSinceEpoch(millis).date();
    const int level = groupLevel(zoomLevel);
    if (level == 0)
        return QString::number(date.year());
    const QString yearMonth = QStringLiteral("%1-%2").arg(date.year()).arg(pad2(date.month()));
    if (level == 1)
        return yearMonth;
    return QStringLiteral("%1-%2").arg(yearMonth, pad2(date.day()));
}

QVector<DateSection> DateGrouper::buildSections(const QVector<PhotoItem> &photos,
                                               const SortMode &mode, int zoomLevel)
{
    if (photos.isEmpty())
        return {};
    QMap<QString, QVector<PhotoItem>> groups;
    for (const PhotoItem &photo : photos) {
        const qint64 millis = mode.field == SortField::DateTaken
                                  ? PhotoDates::effectiveDateTakenMs(photo)
                                  : photo.modifiedAtMs;
        groups[dateKey(millis, zoomLevel)].push_back(photo);
    }
    QVector<DateSection> out;
    if (mode.order == SortOrder::Ascending) {
        for (auto it = groups.cbegin(); it != groups.cend(); ++it)
            out.push_back({DateLabels::sectionLabel(it.key()), it.value()});
    } else {
        for (auto it = groups.cend(); it != groups.cbegin();) {
            --it;
            out.push_back({DateLabels::sectionLabel(it.key()), it.value()});
        }
    }
    return out;
}

int ZoomLevels::clamp(int level)
{
    return std::clamp(level, Min, Max);
}

double ZoomLevels::rowHeight(int level, double width)
{
    static const double baseHeights[] = {56.0, 72.0, 112.0, 170.0};
    const double base = baseHeights[clamp(level)];
    if (width < 600.0)
        return base * 0.7;
    if (width < 900.0)
        return base * 0.85;
    return base;
}

QVector<GridRow> JustifiedLayout::buildRows(
    const QVector<PhotoItem> &photos, double layoutWidth, double rowHeight,
    const std::function<double(const PhotoItem &)> &aspectRatio)
{
    if (photos.isEmpty())
        return {};
    const double available = std::max(1.0, layoutWidth - HPadding * 2.0);
    QVector<GridRow> rows;
    GridRow current;
    current.height = rowHeight;
    double currentWidth = 0.0;
    for (const PhotoItem &photo : photos) {
        const double raw = aspectRatio(photo);
        const double ratio = std::isfinite(raw) && raw > 0.0 ? raw : 1.0;
        const double itemWidth = std::clamp(rowHeight * ratio, 1.0, available);
        const double gap = current.items.isEmpty() ? 0.0 : Spacing;
        if (!current.items.isEmpty() && currentWidth + gap + itemWidth > available) {
            rows.push_back(current);
            current = GridRow();
            current.height = rowHeight;
            currentWidth = 0.0;
        }
        currentWidth += (current.items.isEmpty() ? 0.0 : Spacing) + itemWidth;
        current.items.push_back({photo, itemWidth});
    }
    if (!current.items.isEmpty())
        rows.push_back(current);
    return rows;
}

GridLayout JustifiedLayout::build(
    const QVector<DateSection> &sections, double layoutWidth, double rowHeight,
    const std::function<double(const PhotoItem &)> &aspectRatio)
{
    GridLayout layout;
    layout.width = layoutWidth;
    layout.rowHeight = rowHeight;
    double offset = 0.0;
    for (int sectionIndex = 0; sectionIndex < sections.size(); sectionIndex++) {
        const QVector<GridRow> rows =
            buildRows(sections[sectionIndex].photos, layoutWidth, rowHeight, aspectRatio);
        layout.rowsBySection.push_back(rows);
        layout.entries.push_back({sectionIndex, -1, offset, HeaderHeight});
        offset += HeaderHeight;
        for (int rowIndex = 0; rowIndex < rows.size(); rowIndex++) {
            const double entryHeight = rows[rowIndex].height + Spacing;
            layout.entries.push_back({sectionIndex, rowIndex, offset, entryHeight});
            offset += entryHeight;
        }
    }
    layout.totalHeight = offset;
    return layout;
}

double displayAspectRatio(double ratio, int quarterTurns)
{
    const double safe = std::isfinite(ratio) && ratio > 0.0 ? ratio : 1.0;
    const int turns = ((quarterTurns % 4) + 4) % 4;
    return turns % 2 == 1 ? 1.0 / safe : safe;
}
