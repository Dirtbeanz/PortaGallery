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
    if (zoomLevel <= 1)
        return 0;
    if (zoomLevel == 2)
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
    // Five levels with clearer steps. Level 2 keeps the old 72 px default,
    // level 0 adds a wider overview, and level 4 is a larger close-up.
    static const double baseHeights[] = {30.0, 48.0, 72.0, 116.0, 200.0};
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
    int photoCount = 0;
    for (const DateSection &section : sections)
        photoCount += section.photos.size();
    layout.entryByPhotoPath.reserve(photoCount);
    double offset = 0.0;
    for (int sectionIndex = 0; sectionIndex < sections.size(); sectionIndex++) {
        const QVector<GridRow> rows =
            buildRows(sections[sectionIndex].photos, layoutWidth, rowHeight, aspectRatio);
        layout.rowsBySection.push_back(rows);
        layout.entries.push_back({sectionIndex, -1, offset, HeaderHeight});
        offset += HeaderHeight;
        for (int rowIndex = 0; rowIndex < rows.size(); rowIndex++) {
            const double entryHeight = rows[rowIndex].height + Spacing;
            const int entryIndex = layout.entries.size();
            layout.entries.push_back({sectionIndex, rowIndex, offset, entryHeight});
            for (const GridItem &item : rows[rowIndex].items)
                layout.entryByPhotoPath.insert(item.photo.path, entryIndex);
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

int Timeline::lastIndexAtOrBefore(const GridLayout &layout, double y)
{
    const int size = layout.entries.size();
    if (size == 0)
        return -1;
    int lo = 0;
    int hi = size - 1;
    int index = 0;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (layout.entries[mid].start <= y) {
            index = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return index;
}

int DateIndicator::activeSectionIndex(const GridLayout &layout, double scrollOffset,
                                      double viewportHeight)
{
    if (layout.entries.isEmpty())
        return -1;
    const double target = scrollOffset + (viewportHeight > 0.0 ? viewportHeight / 2.0 : 0.0);
    const int index = Timeline::lastIndexAtOrBefore(layout, target);
    if (index < 0 || index >= layout.entries.size())
        return -1;
    const int section = layout.entries[index].sectionIndex;
    return section >= 0 ? section : -1;
}

QString DateIndicator::activeLabel(const GridLayout &layout, const QVector<DateSection> &sections,
                                   double scrollOffset, double viewportHeight)
{
    const int index = activeSectionIndex(layout, scrollOffset, viewportHeight);
    if (index < 0 || index >= sections.size())
        return QString();
    return sections[index].header;
}

std::optional<ZoomAnchor> GridAnchor::capture(const GridLayout &layout,
                                               const QVector<DateSection> &sections,
                                               double scrollOffset)
{
    if (sections.isEmpty() || layout.entries.isEmpty())
        return std::nullopt;
    const double offset = scrollOffset + 8.0;
    const int index = Timeline::lastIndexAtOrBefore(layout, offset);
    if (index < 0 || index >= layout.entries.size())
        return std::nullopt;
    const TimelineEntry &entry = layout.entries[index];
    if (entry.sectionIndex < 0 || entry.sectionIndex >= sections.size())
        return std::nullopt;
    const DateSection &section = sections[entry.sectionIndex];
    if (section.photos.isEmpty())
        return std::nullopt;
    QString path = section.photos.first().path;
    if (entry.rowIndex >= 0 && entry.sectionIndex < layout.rowsBySection.size()) {
        const QVector<GridRow> &rows = layout.rowsBySection[entry.sectionIndex];
        if (entry.rowIndex < rows.size() && !rows[entry.rowIndex].items.isEmpty())
            path = rows[entry.rowIndex].items.first().photo.path;
    }
    ZoomAnchor anchor;
    anchor.path = path;
    anchor.inHeader = entry.isHeader();
    anchor.fallbackSectionIndex = entry.sectionIndex;
    if (!anchor.inHeader && entry.sectionIndex < layout.rowsBySection.size()) {
        const QVector<GridRow> &rows = layout.rowsBySection[entry.sectionIndex];
        const int rowCount = std::clamp(entry.rowIndex, 0, int(rows.size()));
        for (int r = 0; r < rowCount; ++r)
            anchor.fallbackPhotoIndex += rows[r].items.size();
    }
    double anchorHeight = entry.height;
    if (entry.rowIndex >= 0 && entry.sectionIndex < layout.rowsBySection.size()) {
        const QVector<GridRow> &rows = layout.rowsBySection[entry.sectionIndex];
        if (entry.rowIndex < rows.size())
            anchorHeight = rows[entry.rowIndex].height;
    }
    anchor.fraction = anchorHeight <= 0.0
                          ? 0.0
                          : std::clamp((offset - entry.start) / anchorHeight, 0.0, 1.0);
    bool afterAnchor = false;
    for (int sectionIndex = entry.sectionIndex;
         sectionIndex < sections.size() && anchor.fallbackPaths.size() < 32; ++sectionIndex) {
        for (const PhotoItem &photo : sections[sectionIndex].photos) {
            if (!afterAnchor) {
                if (photo.path == path)
                    afterAnchor = true;
                continue;
            }
            if (photo.path == path)
                continue;
            anchor.fallbackPaths << photo.path;
            if (anchor.fallbackPaths.size() >= 32)
                break;
        }
    }
    return anchor;
}

std::optional<double> GridAnchor::restoreOffset(const GridLayout &layout,
                                                 const QVector<DateSection> &sections,
                                                 const ZoomAnchor &anchor)
{
    if (sections.isEmpty() || layout.rowsBySection.isEmpty())
        return std::nullopt;
    const auto offsetFor = [&](const QString &path, double fraction,
                               bool inHeader) -> std::optional<double> {
        const auto it = layout.entryByPhotoPath.constFind(path);
        if (it == layout.entryByPhotoPath.cend())
            return std::nullopt;
        const int entryIndex = it.value();
        if (entryIndex < 0 || entryIndex >= layout.entries.size())
            return std::nullopt;
        const TimelineEntry &entry = layout.entries[entryIndex];
        if (entry.rowIndex < 0 || entry.sectionIndex < 0 ||
            entry.sectionIndex >= layout.rowsBySection.size()) {
            return std::nullopt;
        }
        const QVector<GridRow> &rows = layout.rowsBySection[entry.sectionIndex];
        if (entry.rowIndex >= rows.size())
            return std::nullopt;
        // capture() reads the layout 8 px below the scroll offset; remove it here.
        if (inHeader) {
            const double headerStart = entry.start - JustifiedLayout::HeaderHeight;
            return headerStart + fraction * JustifiedLayout::HeaderHeight - 8.0;
        }
        return entry.start + fraction * rows[entry.rowIndex].height - 8.0;
    };
    if (const auto offset = offsetFor(anchor.path, anchor.fraction, anchor.inHeader))
        return offset;
    for (const QString &fallback : anchor.fallbackPaths) {
        if (const auto offset = offsetFor(fallback, 0.0, false))
            return offset;
    }
    if (anchor.fallbackSectionIndex >= 0) {
        const int start = std::clamp(anchor.fallbackSectionIndex, 0, int(sections.size()) - 1);
        int chosen = -1;
        for (int i = start; i < sections.size(); ++i) {
            if (!sections[i].photos.isEmpty()) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0) {
            for (int i = start; i >= 0; --i) {
                if (!sections[i].photos.isEmpty()) {
                    chosen = i;
                    break;
                }
            }
        }
        if (chosen >= 0) {
            const QVector<PhotoItem> &photos = sections[chosen].photos;
            const int photoIndex = std::clamp(anchor.fallbackPhotoIndex, 0, int(photos.size()) - 1);
            if (const auto offset = offsetFor(photos[photoIndex].path, 0.0, false))
                return offset;
        }
    }
    return std::nullopt;
}

VisibleItemsPlanner::EntryRange VisibleItemsPlanner::visibleEntryRange(const GridLayout &layout,
                                                                       double scrollOffset,
                                                                       double viewportHeight,
                                                                       double cacheMargin)
{
    if (layout.entries.isEmpty())
        return {};
    const double top = scrollOffset - cacheMargin;
    const double bottom = scrollOffset + viewportHeight + cacheMargin;
    if (bottom < layout.entries.first().start)
        return {};
    int first = Timeline::lastIndexAtOrBefore(layout, top);
    if (first < 0)
        first = 0;
    if (first < layout.entries.size() &&
        layout.entries[first].start + layout.entries[first].height < top)
        first++;
    if (first >= layout.entries.size())
        return {};
    int last = Timeline::lastIndexAtOrBefore(layout, bottom);
    if (last < first)
        return {};
    if (layout.entries[last].start > bottom)
        return {};
    return {first, last};
}

QVector<PhotoItem> VisibleItemsPlanner::photosForEntries(const GridLayout &layout, int firstEntry,
                                                         int lastEntry)
{
    QVector<PhotoItem> out;
    if (layout.entries.isEmpty() || firstEntry > lastEntry)
        return out;
    const int from = std::max(0, firstEntry);
    const int to = std::min(lastEntry, int(layout.entries.size()) - 1);
    if (from > to)
        return out;
    for (int i = from; i <= to; ++i) {
        const TimelineEntry &entry = layout.entries[i];
        if (entry.rowIndex < 0 || entry.sectionIndex < 0 ||
            entry.sectionIndex >= layout.rowsBySection.size())
            continue;
        const QVector<GridRow> &rows = layout.rowsBySection[entry.sectionIndex];
        if (entry.rowIndex >= rows.size())
            continue;
        for (const GridItem &item : rows[entry.rowIndex].items)
            out.push_back(item.photo);
    }
    return out;
}

QVector<PhotoItem> VisibleItemsPlanner::visiblePhotos(const GridLayout &layout,
                                                      double scrollOffset, double viewportHeight,
                                                      double cacheMargin)
{
    const EntryRange range = visibleEntryRange(layout, scrollOffset, viewportHeight, cacheMargin);
    if (!range.isValid())
        return {};
    return photosForEntries(layout, range.first, range.last);
}
