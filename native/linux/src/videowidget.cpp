#include "videowidget.h"

#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMetaObject>
#include <QOpenGLContext>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

#include <mpv/client.h>
#include <mpv/render.h>
#include <mpv/render_gl.h>

namespace {

qint64 currentEntryId(mpv_handle *mpv)
{
    mpv_node node;
    if (mpv_get_property(mpv, "playlist", MPV_FORMAT_NODE, &node) < 0)
        return 0;
    qint64 id = 0;
    if (node.format == MPV_FORMAT_NODE_ARRAY && node.u.list) {
        const mpv_node_list *entries = node.u.list;
        for (int i = 0; i < entries->num && id == 0; i++) {
            const mpv_node &entry = entries->values[i];
            if (entry.format != MPV_FORMAT_NODE_MAP || !entry.u.list)
                continue;
            for (int j = 0; j < entry.u.list->num; j++) {
                if (qstrcmp(entry.u.list->keys[j], "id") == 0 &&
                    entry.u.list->values[j].format == MPV_FORMAT_INT64) {
                    id = entry.u.list->values[j].u.int64;
                    break;
                }
            }
        }
    }
    mpv_free_node_contents(&node);
    return id;
}

} // namespace

MpvGlWidget::MpvGlWidget(DiagnosticLog *diagnostics, QWidget *parent)
    : QOpenGLWidget(parent), m_diagnostics(diagnostics)
{
    setMinimumSize(480, 360);
    setFocusPolicy(Qt::NoFocus);

    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(200);
    connect(m_pollTimer, &QTimer::timeout, this, &MpvGlWidget::poll);

    m_firstFrameTimer = new QTimer(this);
    m_firstFrameTimer->setSingleShot(true);
    connect(m_firstFrameTimer, &QTimer::timeout, this, [this] {
        if (m_path.isEmpty() || m_firstFrameSeen || m_failed)
            return;
        if (m_diagnostics)
            m_diagnostics->log(QStringLiteral("VIDEO FIRST FRAME ERROR path=%1").arg(m_path));
        fail(QStringLiteral("In-app video rendering did not start."));
    });
}

MpvGlWidget::~MpvGlWidget()
{
    m_pollTimer->stop();
    m_firstFrameTimer->stop();
    if (m_mpv) {
        if (context())
            makeCurrent();
        teardownMpv();
        if (context())
            doneCurrent();
    }
}

void *MpvGlWidget::getProcAddress(void *ctx, const char *name)
{
    auto *context = static_cast<QOpenGLContext *>(ctx);
    return context ? reinterpret_cast<void *>(context->getProcAddress(name)) : nullptr;
}

void MpvGlWidget::updateCallback(void *ctx)
{
    auto *self = static_cast<MpvGlWidget *>(ctx);
    QMetaObject::invokeMethod(self, [self] { self->onFrameReady(); }, Qt::QueuedConnection);
}

void MpvGlWidget::initializeGL()
{
    initializeOpenGLFunctions();
    if (m_initialized)
        return;
    m_initialized = true;
    initializeMpv();
    if (m_mpv && !m_path.isEmpty() && !m_failed)
        loadFile();
}

void MpvGlWidget::initializeMpv()
{
    m_mpv = mpv_create();
    if (!m_mpv) {
        fail(QStringLiteral("Could not start the video engine."));
        return;
    }
    const auto option = [this](const char *name, const char *value) {
        mpv_set_option_string(m_mpv, name, value);
    };
    option("vo", "libmpv");
    option("hwdec", "no");
    option("keep-open", "yes");
    option("idle", "yes");
    option("pause", "no");
    option("osc", "no");
    option("osd-level", "0");
    option("input-default-bindings", "no");
    option("input-vo-keyboard", "no");
    option("force-window", "no");
    option("terminal", "no");
    option("config", "no");

    const int init = mpv_initialize(m_mpv);
    if (init < 0) {
        const QString reason = QString::fromUtf8(mpv_error_string(init));
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
        fail(QStringLiteral("Could not start the video engine: %1").arg(reason));
        return;
    }
    mpv_request_log_messages(m_mpv, "warn");

    QOpenGLContext *glContext = QOpenGLContext::currentContext();
    if (!glContext) {
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
        fail(QStringLiteral("No OpenGL context is available."));
        return;
    }
    mpv_opengl_init_params glParams{&MpvGlWidget::getProcAddress, glContext};
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glParams},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    const int rc = mpv_render_context_create(&m_renderCtx, m_mpv, params);
    if (rc < 0) {
        const QString reason = QString::fromUtf8(mpv_error_string(rc));
        m_renderCtx = nullptr;
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
        fail(QStringLiteral("In-app video rendering is not available: %1").arg(reason));
        return;
    }
    mpv_render_context_set_update_callback(m_renderCtx, &MpvGlWidget::updateCallback, this);
}

void MpvGlWidget::teardownMpv()
{
    if (!m_mpv)
        return;
    if (m_renderCtx) {
        mpv_render_context_set_update_callback(m_renderCtx, nullptr, nullptr);
        mpv_render_context_free(m_renderCtx);
        m_renderCtx = nullptr;
    }
    mpv_terminate_destroy(m_mpv);
    m_mpv = nullptr;
}

void MpvGlWidget::loadFile()
{
    if (!m_mpv || m_path.isEmpty())
        return;
    const QByteArray file = QFile::encodeName(m_path);
    const char *args[] = {"loadfile", file.constData(), "replace", nullptr};
    const int rc = mpv_command(m_mpv, args);
    if (rc < 0) {
        fail(QStringLiteral("Could not open the video: %1").arg(QString::fromUtf8(mpv_error_string(rc))));
        return;
    }
    m_entryId = currentEntryId(m_mpv);
    mpv_set_property_string(m_mpv, "pause", "no");
    m_state.setPlaying(true);
    m_firstFrameSeen = false;
    m_frameAvailable = false;
    m_firstFrameTimer->start(5000);
    m_pollTimer->start();
    emit stateChanged();
}

void MpvGlWidget::play(const QString &path)
{
    if (!QFileInfo(path).isFile()) {
        m_path = path;
        fail(QStringLiteral("Video file not found."));
        return;
    }
    m_path = path;
    m_failed = false;
    m_firstFrameSeen = false;
    m_frameAvailable = false;
    m_state = PlaybackState();
    m_state.setPlaying(true);
    if (m_initialized) {
        if (!m_mpv) {
            fail(QStringLiteral("In-app video rendering is not available."));
            return;
        }
        loadFile();
    }
    emit stateChanged();
}

void MpvGlWidget::stop()
{
    m_path.clear();
    m_entryId = 0;
    m_failed = false;
    m_firstFrameSeen = false;
    m_frameAvailable = false;
    m_firstFrameTimer->stop();
    m_pollTimer->stop();
    m_state = PlaybackState();
    if (m_mpv && m_renderCtx)
        mpv_command_string(m_mpv, "stop");
    update();
    emit stateChanged();
}

void MpvGlWidget::pause()
{
    if (!m_mpv || m_path.isEmpty())
        return;
    mpv_set_property_string(m_mpv, "pause", "yes");
    m_state.setPlaying(false);
    emit stateChanged();
}

void MpvGlWidget::togglePause()
{
    if (!m_mpv || m_path.isEmpty())
        return;
    if (m_state.playing()) {
        pause();
        return;
    }
    const bool atEnd = m_state.hasDuration() &&
                       m_state.position() >= m_state.duration() - 250;
    if (atEnd) {
        mpv_command_string(m_mpv, "seek 0 absolute");
        m_state.setPosition(0);
    }
    mpv_set_property_string(m_mpv, "pause", "no");
    m_state.setPlaying(true);
    emit stateChanged();
}

void MpvGlWidget::seekTo(qint64 ms)
{
    if (!m_mpv || m_path.isEmpty())
        return;
    qint64 target = qMax<qint64>(0, ms);
    if (m_state.hasDuration())
        target = qMin(target, m_state.duration());
    const QByteArray command = QStringLiteral("seek %1 absolute")
                                   .arg(QString::number(double(target) / 1000.0, 'f', 3))
                                   .toUtf8();
    mpv_command_string(m_mpv, command.constData());
    m_state.setPosition(target);
    emit stateChanged();
}

void MpvGlWidget::setMuted(bool muted)
{
    if (!m_mpv || m_path.isEmpty())
        return;
    mpv_set_property_string(m_mpv, "mute", muted ? "yes" : "no");
    m_state.setMuted(muted);
    emit stateChanged();
}

void MpvGlWidget::fail(const QString &message)
{
    if (m_failed)
        return;
    m_failed = true;
    m_state.setPlaying(false);
    m_pollTimer->stop();
    m_firstFrameTimer->stop();
    if (m_mpv && m_renderCtx)
        mpv_command_string(m_mpv, "stop");
    emit stateChanged();
    QMetaObject::invokeMethod(this, [this, path = m_path, message] { emit playbackFailed(path, message); },
                              Qt::QueuedConnection);
}

void MpvGlWidget::onFrameReady()
{
    if (!m_renderCtx)
        return;
    const uint64_t flags = mpv_render_context_update(m_renderCtx);
    if (!(flags & MPV_RENDER_UPDATE_FRAME))
        return;
    m_frameAvailable = true;
    update();
}

void MpvGlWidget::paintGL()
{
    if (!m_renderCtx || m_path.isEmpty()) {
        glClearColor(0.09f, 0.09f, 0.11f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }
    // Drop stale GL errors so libmpv starts with a clean error state.
    while (glGetError() != GL_NO_ERROR) {
    }
    const double ratio = devicePixelRatioF();
    mpv_opengl_fbo fbo{static_cast<int>(defaultFramebufferObject()),
                       static_cast<int>(width() * ratio),
                       static_cast<int>(height() * ratio), 0};
    int flipY = 1;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_OPENGL_FBO, &fbo},
        {MPV_RENDER_PARAM_FLIP_Y, &flipY},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    const int rc = mpv_render_context_render(m_renderCtx, params);
    if (rc < 0)
        return;
    mpv_render_context_report_swap(m_renderCtx);
    if (m_frameAvailable) {
        m_frameAvailable = false;
        if (!m_firstFrameSeen) {
            m_firstFrameSeen = true;
            m_firstFrameTimer->stop();
        }
    }
}

void MpvGlWidget::resizeGL(int, int)
{
}

void MpvGlWidget::poll()
{
    drainEvents();
    if (m_failed || !m_mpv || m_path.isEmpty())
        return;
    const PlaybackState before = m_state;
    double duration = 0.0;
    if (mpv_get_property(m_mpv, "duration", MPV_FORMAT_DOUBLE, &duration) >= 0 && duration > 0.0)
        m_state.setDuration(qint64(duration * 1000.0));
    double position = 0.0;
    if (mpv_get_property(m_mpv, "time-pos", MPV_FORMAT_DOUBLE, &position) >= 0 && position >= 0.0)
        m_state.setPosition(qint64(position * 1000.0));
    int pause = 0;
    if (mpv_get_property(m_mpv, "pause", MPV_FORMAT_FLAG, &pause) >= 0)
        m_state.setPlaying(pause == 0);
    int mute = 0;
    if (mpv_get_property(m_mpv, "mute", MPV_FORMAT_FLAG, &mute) >= 0)
        m_state.setMuted(mute != 0);
    if (m_state.position() != before.position() || m_state.duration() != before.duration() ||
        m_state.playing() != before.playing() || m_state.muted() != before.muted())
        emit stateChanged();
}

void MpvGlWidget::drainEvents()
{
    if (!m_mpv)
        return;
    while (true) {
        mpv_event *event = mpv_wait_event(m_mpv, 0);
        if (!event || event->event_id == MPV_EVENT_NONE)
            break;
        if (event->event_id == MPV_EVENT_LOG_MESSAGE) {
            const auto *message = static_cast<mpv_event_log_message *>(event->data);
            if (!message || !message->level || !message->text)
                continue;
            if (qstrcmp(message->level, "error") == 0 || qstrcmp(message->level, "fatal") == 0) {
                const QString text = QString::fromUtf8(message->text).trimmed();
                if (m_diagnostics)
                    m_diagnostics->log(QStringLiteral("MPV %1: %2")
                                           .arg(QString::fromUtf8(message->level), text));
            }
        } else if (event->event_id == MPV_EVENT_END_FILE) {
            const auto *end = static_cast<mpv_event_end_file *>(event->data);
            if (!end || m_entryId == 0 || end->playlist_entry_id != m_entryId)
                continue;
            if (end->reason == MPV_END_FILE_REASON_ERROR) {
                const QString reason = QString::fromUtf8(mpv_error_string(end->error));
                if (m_diagnostics)
                    m_diagnostics->log(QStringLiteral("VIDEO ERROR path=%1 error=%2")
                                           .arg(m_path, reason));
                fail(QStringLiteral("Could not play this video: %1").arg(reason));
            } else if (end->reason == MPV_END_FILE_REASON_EOF) {
                m_state.setPlaying(false);
                emit stateChanged();
            }
        }
    }
}

VideoPlayerWidget::VideoPlayerWidget(DiagnosticLog *diagnostics, QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_view = new MpvGlWidget(diagnostics, this);
    layout->addWidget(m_view, 1);

    auto *controls = new QWidget(this);
    controls->setObjectName(QStringLiteral("videoControls"));
    controls->setAttribute(Qt::WA_StyledBackground, true);
    auto *row = new QHBoxLayout(controls);
    row->setContentsMargins(10, 8, 10, 8);

    m_playButton = new QPushButton(QStringLiteral("Play"), controls);
    m_playButton->setToolTip(QStringLiteral("Play or pause (Space)"));
    m_positionLabel = new QLabel(QStringLiteral("00:00"), controls);
    m_positionLabel->setMinimumWidth(46);
    m_slider = new QSlider(Qt::Horizontal, controls);
    m_slider->setRange(0, VideoPlayback::SliderMax);
    m_slider->setSingleStep(10);
    m_slider->setPageStep(100);
    m_durationLabel = new QLabel(QStringLiteral("00:00"), controls);
    m_durationLabel->setMinimumWidth(46);
    m_muteButton = new QPushButton(QStringLiteral("Mute"), controls);
    m_muteButton->setToolTip(QStringLiteral("Mute or unmute"));
    for (QPushButton *button : {m_playButton, m_muteButton})
        button->setFocusPolicy(Qt::NoFocus);
    m_slider->setFocusPolicy(Qt::NoFocus);

    row->addWidget(m_playButton);
    row->addWidget(m_positionLabel);
    row->addWidget(m_slider, 1);
    row->addWidget(m_durationLabel);
    row->addWidget(m_muteButton);
    layout->addWidget(controls);

    connect(m_playButton, &QPushButton::clicked, this, &VideoPlayerWidget::togglePause);
    connect(m_muteButton, &QPushButton::clicked, this, [this] {
        setMuted(!m_view->isMuted());
    });
    connect(m_slider, &QSlider::sliderPressed, this, [this] {
        m_seeking = true;
    });
    connect(m_slider, &QSlider::sliderMoved, this, [this](int value) {
        if (m_seeking)
            m_positionLabel->setText(VideoPlayback::formatTime(m_view->state().seekTarget(value)));
    });
    connect(m_slider, &QSlider::sliderReleased, this, [this] {
        if (!m_seeking)
            return;
        m_seeking = false;
        seekTo(m_view->state().seekTarget(m_slider->value()));
    });
    connect(m_view, &MpvGlWidget::stateChanged, this, &VideoPlayerWidget::onStateChanged);
    connect(m_view, &MpvGlWidget::playbackFailed, this, &VideoPlayerWidget::playbackFailed);
    onStateChanged();
}

void VideoPlayerWidget::play(const QString &path)
{
    m_seeking = false;
    m_view->play(path);
    onStateChanged();
}

void VideoPlayerWidget::stop()
{
    m_seeking = false;
    m_view->stop();
    onStateChanged();
}

void VideoPlayerWidget::pause()
{
    m_view->pause();
}

void VideoPlayerWidget::togglePause()
{
    m_view->togglePause();
}

void VideoPlayerWidget::seekTo(qint64 ms)
{
    m_view->seekTo(ms);
}

void VideoPlayerWidget::setMuted(bool muted)
{
    m_view->setMuted(muted);
}

void VideoPlayerWidget::onStateChanged()
{
    const PlaybackState state = m_view->state();
    const bool hasVideo = !m_view->currentPath().isEmpty();
    if (!m_seeking) {
        const QSignalBlocker blocker(m_slider);
        m_slider->setValue(state.sliderValue());
        m_positionLabel->setText(VideoPlayback::formatTime(state.position()));
    }
    m_slider->setEnabled(state.hasDuration());
    m_durationLabel->setText(VideoPlayback::formatTime(state.duration()));
    m_playButton->setText(state.playing() ? QStringLiteral("Pause") : QStringLiteral("Play"));
    m_playButton->setEnabled(hasVideo);
    m_muteButton->setText(state.muted() ? QStringLiteral("Unmute") : QStringLiteral("Mute"));
    m_muteButton->setEnabled(hasVideo);
}
