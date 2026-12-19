#pragma once

#include <QDate>
#include <QStringList>
#include <QVector>

/** Pure viewer edit helpers: tag parsing and local date conversion. */
namespace ViewerEdits {
QStringList parseTags(const QString &input);
qint64 startOfDayMs(const QDate &date);
QDate dateFromMs(qint64 ms);
} // namespace ViewerEdits

/** Pure viewer state: current photo, zoom level, and rotation. */
class ViewerState {
public:
    explicit ViewerState(int count = 0);

    int count() const { return m_count; }
    void setCount(int count);
    int index() const { return m_index; }
    void setIndex(int index);

    /** Move to the next or previous photo. Wraps. Returns false when empty. */
    bool next();
    bool previous();
    bool first();
    bool last();

    double zoom() const;
    bool zoomIn();
    bool zoomOut();
    void resetZoom();

    int rotationTurns() const { return m_turns; }
    void setRotationTurns(int turns) { m_turns = normalizeQuarterTurns(turns); }
    void rotateLeft();
    void rotateRight();
    static int normalizeQuarterTurns(int turns);

private:
    int m_count = 0;
    int m_index = 0;
    int m_zoomIndex = 0;
    int m_turns = 0;
};
