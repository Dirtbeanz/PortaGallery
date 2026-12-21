#pragma once

#include "database.h"
#include "scanner.h"
#include "viewerstate.h"

#include <QDialog>
#include <QImage>
#include <QMap>
#include <QPointF>
#include <QSet>

class DiagnosticLog;
class QLabel;
class QPushButton;
class QStackedWidget;
class VideoPlayerWidget;

/** Image area with fit-to-window zoom, pan, wheel zoom, and double-click reset. */
class ImageView : public QWidget {
    Q_OBJECT

public:
    explicit ImageView(QWidget *parent = nullptr);
    void setImage(const QImage &image);
    void setMessage(const QString &message);
    void setZoom(double zoom);
    double zoom() const { return m_zoom; }

signals:
    void zoomStepRequested(int direction);
    void resetRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void clampOffset();

    QImage m_image;
    QString m_message;
    double m_zoom = 1.0;
    QPointF m_offset;
    QPointF m_lastPos;
    bool m_dragging = false;
};

/** Photo viewer: previous/next, video playback, zoom, keyboard shortcuts, EXIF info, rotate, favorite, trash. */
class ViewerDialog : public QDialog {
    Q_OBJECT

public:
    ViewerDialog(QVector<PhotoItem> items, int startIndex, const QString &libraryRoot,
                 Database *db, QWidget *parent = nullptr, DiagnosticLog *diagnostics = nullptr);
    bool changed() const { return m_changed; }

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    void loadCurrent();
    void updateInfo();
    void updateButtons();
    void applyZoom();
    void navigate(int delta);
    void rotate(int delta);
    void toggleFavorite();
    void trashCurrent();
    void editDate();
    void clearDate();
    void editNotes();
    void openExternal();
    void onVideoFailed(const QString &path, const QString &message);
    QString buildInfoHtml() const;

    QVector<PhotoItem> m_items;
    ViewerState m_state;
    QString m_libraryRoot;
    Database *m_db = nullptr;
    DiagnosticLog *m_diagnostics = nullptr;
    QMap<QString, int> m_rotations;
    QSet<QString> m_favorites;
    QMap<QString, qint64> m_dateOverrides;
    QMap<QString, PhotoNotes> m_notes;

    QStackedWidget *m_mediaStack = nullptr;
    ImageView *m_view = nullptr;
    VideoPlayerWidget *m_video = nullptr;
    QLabel *m_info = nullptr;
    QLabel *m_counter = nullptr;
    QLabel *m_zoomLabel = nullptr;
    QPushButton *m_favoriteButton = nullptr;
    QPushButton *m_editDateButton = nullptr;
    QPushButton *m_clearDateButton = nullptr;
    QPushButton *m_editNotesButton = nullptr;
    QPushButton *m_openExternalButton = nullptr;
    bool m_changed = false;
};
