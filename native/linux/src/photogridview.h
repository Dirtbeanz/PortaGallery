#pragma once

#include "gridlayout.h"
#include "scanner.h"

#include <QMap>
#include <QPixmap>
#include <QScrollArea>
#include <QStringList>
#include <QVector>

class GridCanvas;

/** Justified photo grid with date headers, selection, and scrolling. */
class PhotoGridWidget : public QScrollArea {
    Q_OBJECT

public:
    explicit PhotoGridWidget(QWidget *parent = nullptr);

    void setContent(const QVector<DateSection> &sections,
                    const QMap<QString, int> &rotationOverrides);
    void clear();
    void setZoomLevel(int level);
    void setThumbnail(const QString &path, const QPixmap &pixmap);
    void refreshTheme();
    QStringList selectedPaths() const;
    void focusGrid();

signals:
    void selectionChanged();
    void photoActivated(int index);

private:
    GridCanvas *m_canvas = nullptr;
};
