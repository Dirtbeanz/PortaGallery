#pragma once

#include "gridlayout.h"
#include "scanner.h"

#include <QMap>
#include <QPixmap>
#include <QScrollArea>
#include <QStringList>
#include <QVector>
#include <optional>

class GridCanvas;
class QLabel;
class QTimer;

/** Justified photo grid with date headers, date indicator, selection, and scrolling. */
class PhotoGridWidget : public QScrollArea {
    Q_OBJECT

public:
    explicit PhotoGridWidget(QWidget *parent = nullptr);
    ~PhotoGridWidget() override;

    void setContent(const QVector<DateSection> &sections,
                    const QMap<QString, int> &rotationOverrides,
                    const std::optional<ZoomAnchor> &anchor = std::nullopt,
                    int zoomLevel = -1);
    void clear();
    void setZoomLevel(int level);
    int zoomLevel() const;
    void setThumbnail(const PhotoItem &item, const QPixmap &pixmap);
    bool needsThumbnail(const PhotoItem &item) const;
    void markThumbnailFailed(const PhotoItem &item);
    void clearThumbnailState();
    void refreshTheme();
    QStringList selectedPaths() const;
    int selectedCount() const;
    void selectAll();
    void clearSelection();
    void focusGrid();
    std::optional<ZoomAnchor> captureAnchor() const;

signals:
    void selectionChanged();
    void photoActivated(int index);
    void trashRequested();
    void visiblePhotosChanged(const QVector<PhotoItem> &photos);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void onScroll(int value);
    void updateIndicator(int scrollValue);
    void hideIndicator();
    void updateIndicatorStyle();
    void positionIndicator();
    void scheduleVisibleUpdate();
    void updateVisiblePhotos();
    void restoreAnchor(const ZoomAnchor &anchor, quint64 token);
    void restoreOffsetWithRetry(double target, int attempts, quint64 token);
    int viewportHeight() const;

    GridCanvas *m_canvas = nullptr;
    QLabel *m_indicator = nullptr;
    QTimer *m_indicatorTimer = nullptr;
    QTimer *m_visibleTimer = nullptr;
    quint64 m_scrollToken = 0;
    quint64 m_layoutVersionSeen = 0;
    int m_lastFirstEntry = -2;
    int m_lastLastEntry = -2;
    int m_activeSection = -1;
    bool m_suppressScroll = false;
};
