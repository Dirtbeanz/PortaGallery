#include "videoplayer.h"

#include <QProcess>
#include <QStandardPaths>

namespace {

QString twoDigits(qint64 value)
{
    return QStringLiteral("%1").arg(value, 2, 10, QLatin1Char('0'));
}

QString findExternalPlayer()
{
    QStringList present;
    for (const QString &candidate : ExternalPlayer::candidates()) {
        if (!QStandardPaths::findExecutable(candidate).isEmpty())
            present << candidate;
    }
    return ExternalPlayer::pickExecutable(present);
}

} // namespace

QString VideoPlayback::formatTime(qint64 ms)
{
    if (ms < 0)
        ms = 0;
    const qint64 totalSeconds = ms / 1000;
    const qint64 seconds = totalSeconds % 60;
    const qint64 minutes = (totalSeconds / 60) % 60;
    const qint64 hours = totalSeconds / 3600;
    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(twoDigits(minutes))
            .arg(twoDigits(seconds));
    }
    return QStringLiteral("%1:%2").arg(twoDigits(minutes), twoDigits(seconds));
}

void PlaybackState::setDuration(qint64 ms)
{
    m_durationMs = qMax<qint64>(0, ms);
    if (m_durationMs > 0 && m_positionMs > m_durationMs)
        m_positionMs = m_durationMs;
}

void PlaybackState::setPosition(qint64 ms)
{
    m_positionMs = qMax<qint64>(0, ms);
    if (m_durationMs > 0 && m_positionMs > m_durationMs)
        m_positionMs = m_durationMs;
}

int PlaybackState::sliderValue() const
{
    if (m_durationMs <= 0)
        return 0;
    const qint64 value = m_positionMs * VideoPlayback::SliderMax / m_durationMs;
    return static_cast<int>(qBound<qint64>(0, value, qint64(VideoPlayback::SliderMax)));
}

qint64 PlaybackState::seekTarget(int sliderValue) const
{
    const qint64 value = qBound(0, sliderValue, VideoPlayback::SliderMax);
    return m_durationMs * value / VideoPlayback::SliderMax;
}

QStringList ExternalPlayer::candidates()
{
    return {QStringLiteral("mpv"), QStringLiteral("haruna"), QStringLiteral("vlc"),
            QStringLiteral("celluloid"), QStringLiteral("smplayer"), QStringLiteral("totem")};
}

QString ExternalPlayer::pickExecutable(const QStringList &present)
{
    for (const QString &candidate : candidates()) {
        if (present.contains(candidate))
            return candidate;
    }
    return {};
}

bool ExternalPlayer::launch(const QString &path, QString *error)
{
    const QString exe = findExternalPlayer();
    if (exe.isEmpty()) {
        if (error)
            *error = QStringLiteral("No system video player was found.");
        return false;
    }
    if (!QProcess::startDetached(exe, {path})) {
        if (error)
            *error = QStringLiteral("Could not start %1.").arg(exe);
        return false;
    }
    return true;
}
