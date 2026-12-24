#pragma once

#include "scanner.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>
#include <optional>

/** Sort choice and label, matching the Android SortMode. */
enum class SortField { Name, DateModified, DateTaken, Size };
enum class SortOrder { Ascending, Descending };

struct SortMode {
    SortField field = SortField::DateTaken;
    SortOrder order = SortOrder::Descending;

    QString label() const;
    bool operator==(const SortMode &other) const = default;
};

/** Date rules shared by sorting and grouping. */
namespace PhotoDates {
/** Capture date when present, otherwise the file modified time (spec section 5). */
qint64 effectiveDateTakenMs(const PhotoItem &photo);
}

/** Sorts photos with the Android key rules. Ties keep input order. */
namespace PhotoSorter {
QVector<PhotoItem> sort(const QVector<PhotoItem> &photos, const SortMode &mode);
}

/** English date labels, matching the Android DateLabels. */
namespace DateLabels {
QString monthYearLabel(int year, int month);
QString daySectionLabel(int year, int month, int day);
QString sectionLabel(const QString &key);
}

struct DateSection {
    QString header;
    QVector<PhotoItem> photos;
};

/** Groups sorted photos into date sections, matching the Android DateGrouper. */
namespace DateGrouper {
/** 0 = year (zoom 0 and 1), 1 = month (zoom 2), 2 = day (zoom 3 and 4). */
int groupLevel(int zoomLevel);
QString dateKey(qint64 millis, int zoomLevel);
QVector<DateSection> buildSections(const QVector<PhotoItem> &photos, const SortMode &mode,
                                   int zoomLevel);
}

/** Five zoom levels and row heights in pixels, matching Android ZoomLevels. */
namespace ZoomLevels {
inline constexpr int Min = 0;
inline constexpr int Max = 4;
inline constexpr int Default = 2;
int clamp(int level);
double rowHeight(int level, double width);
}

struct GridItem {
    PhotoItem photo;
    double width = 0.0;
};

struct GridRow {
    QVector<GridItem> items;
    double height = 0.0;
};

/** One timeline entry: a date header (rowIndex < 0) or a row of photos. */
struct TimelineEntry {
    int sectionIndex = 0;
    int rowIndex = -1;
    double start = 0.0;
    double height = 0.0;
    bool isHeader() const { return rowIndex < 0; }
};

struct GridLayout {
    double width = 0.0;
    double rowHeight = 0.0;
    QVector<QVector<GridRow>> rowsBySection;
    QVector<TimelineEntry> entries;
    /** Timeline entry index for each photo path; keeps anchor restore O(1). */
    QHash<QString, int> entryByPhotoPath;
    double totalHeight = 0.0;
};

/** Justified row layout, matching the Android JustifiedLayout. */
namespace JustifiedLayout {
inline constexpr double Spacing = 2.0;
inline constexpr double HPadding = 2.0;
inline constexpr double HeaderHeight = 46.0;

QVector<GridRow> buildRows(const QVector<PhotoItem> &photos, double layoutWidth,
                           double rowHeight,
                           const std::function<double(const PhotoItem &)> &aspectRatio);
GridLayout build(const QVector<DateSection> &sections, double layoutWidth, double rowHeight,
                 const std::function<double(const PhotoItem &)> &aspectRatio);
}

/** Aspect ratio after a quarter-turn rotation override, matching Android ViewerRotation. */
double displayAspectRatio(double ratio, int quarterTurns);

/** Timeline lookups shared by painting, hit testing, and scrolling. */
namespace Timeline {
/** Index of the last entry whose start is at or before [y]; 0 for empty range or -1 if empty. */
int lastIndexAtOrBefore(const GridLayout &layout, double y);
}

/** Active date label for the top-center indicator while scrolling. */
namespace DateIndicator {
/** Section of the entry at the vertical center of the viewport, or -1 for an empty layout. */
int activeSectionIndex(const GridLayout &layout, double scrollOffset, double viewportHeight);
QString activeLabel(const GridLayout &layout, const QVector<DateSection> &sections,
                    double scrollOffset, double viewportHeight);
}

/** Keeps the same region visible when the zoom level changes, like the Android GridAnchor. */
struct ZoomAnchor {
    QString path;
    double fraction = 0.0;
    /// True when the viewport top lies in the section header above the row.
    bool inHeader = false;
    /// Last-resort position when the anchor and fallback photos are all gone.
    int fallbackSectionIndex = -1;
    int fallbackPhotoIndex = 0;
    /// Photos after the anchor in timeline order, used when the anchor is gone.
    QStringList fallbackPaths;
};

namespace GridAnchor {
std::optional<ZoomAnchor> capture(const GridLayout &layout, const QVector<DateSection> &sections,
                                  double scrollOffset);
std::optional<double> restoreOffset(const GridLayout &layout, const QVector<DateSection> &sections,
                                    const ZoomAnchor &anchor);
}

namespace VisibleItemsPlanner {
inline constexpr double DefaultCacheMargin = 800.0;

/** Bounds thumbnail work to visible timeline entries plus a cache margin. */
struct EntryRange {
    int first = 0;
    int last = -1;
    bool isValid() const { return first <= last && last >= 0; }
};

EntryRange visibleEntryRange(const GridLayout &layout, double scrollOffset, double viewportHeight,
                             double cacheMargin = DefaultCacheMargin);
QVector<PhotoItem> photosForEntries(const GridLayout &layout, int firstEntry, int lastEntry);
QVector<PhotoItem> visiblePhotos(const GridLayout &layout, double scrollOffset,
                                 double viewportHeight,
                                 double cacheMargin = DefaultCacheMargin);
}
