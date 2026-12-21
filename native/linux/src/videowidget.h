#pragma once

#include "diagnostics.h"
#include "videoplayer.h"

#include <QOpenGLFunctions>
#include <QOpenGLWidget>
#include <QWidget>

class QLabel;
class QPushButton;
class QSlider;
class QTimer;
typedef struct mpv_handle mpv_handle;
typedef struct mpv_render_context mpv_render_context;

/** Renders libmpv video into a QOpenGLWidget (OpenGL on X11 and Wayland). */
class MpvGlWidget : public QOpenGLWidget, protected QOpenGLFunctions {
    Q_OBJECT

public:
    explicit MpvGlWidget(DiagnosticLog *diagnostics = nullptr, QWidget *parent = nullptr);
    ~MpvGlWidget() override;

    void play(const QString &path);
    void stop();
    void pause();
    void togglePause();
    void seekTo(qint64 ms);
    void setMuted(bool muted);

    bool isMuted() const { return m_state.muted(); }
    PlaybackState state() const { return m_state; }
    QString currentPath() const { return m_path; }

signals:
    void stateChanged();
    void playbackFailed(const QString &path, const QString &message);

protected:
    void initializeGL() override;
    void paintGL() override;
    void resizeGL(int w, int h) override;

private:
    void initializeMpv();
    void teardownMpv();
    void loadFile();
    void poll();
    void drainEvents();
    void onFrameReady();
    void fail(const QString &message);
    static void updateCallback(void *ctx);
    static void *getProcAddress(void *ctx, const char *name);

    DiagnosticLog *m_diagnostics = nullptr;
    mpv_handle *m_mpv = nullptr;
    mpv_render_context *m_renderCtx = nullptr;
    QTimer *m_pollTimer = nullptr;
    QTimer *m_firstFrameTimer = nullptr;
    QString m_path;
    PlaybackState m_state;
    qint64 m_entryId = 0;
    bool m_initialized = false;
    bool m_failed = false;
    bool m_firstFrameSeen = false;
    bool m_frameAvailable = false;
};

/** libmpv video view with play/pause, seek, and mute controls. */
class VideoPlayerWidget : public QWidget {
    Q_OBJECT

public:
    explicit VideoPlayerWidget(DiagnosticLog *diagnostics = nullptr, QWidget *parent = nullptr);

    void play(const QString &path);
    void stop();
    void pause();
    void togglePause();
    void seekTo(qint64 ms);
    void setMuted(bool muted);

signals:
    void playbackFailed(const QString &path, const QString &message);

private slots:
    void onStateChanged();

private:
    MpvGlWidget *m_view = nullptr;
    QPushButton *m_playButton = nullptr;
    QPushButton *m_muteButton = nullptr;
    QSlider *m_slider = nullptr;
    QLabel *m_positionLabel = nullptr;
    QLabel *m_durationLabel = nullptr;
    bool m_seeking = false;
};
