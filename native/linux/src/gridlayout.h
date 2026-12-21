#pragma once

#include "scanner.h"

#include <QString>
#include <QVector>
#include <functional>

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
/** 0 = year, 1 = month, 2 and 3 = day. */
int groupLevel(int zoomLevel);
QString dateKey(qint64 millis, int zoomLevel);
QVector<DateSection> buildSections(const QVector<PhotoItem> &photos, const SortMode &mode,
                                   int zoomLevel);
}

/** Four zoom levels and row heights in pixels, matching Android ZoomLevels. */
namespace ZoomLevels {
inline constexpr int Min = 0;
inline constexpr int Max = 3;
inline constexpr int Default = 1;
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
