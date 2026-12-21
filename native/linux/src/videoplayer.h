#pragma once

#include <QString>
#include <QStringList>

/** Pure helpers for the Linux video player UI. */
namespace VideoPlayback {
constexpr int SliderMax = 1000;
QString formatTime(qint64 ms);
} // namespace VideoPlayback

/** Playback control state: position, duration, play/pause, mute. */
class PlaybackState {
public:
    void setDuration(qint64 ms);
    qint64 duration() const { return m_durationMs; }
    bool hasDuration() const { return m_durationMs > 0; }

    void setPosition(qint64 ms);
    qint64 position() const { return m_positionMs; }

    void setPlaying(bool playing) { m_playing = playing; }
    bool playing() const { return m_playing; }

    void setMuted(bool muted) { m_muted = muted; }
    bool muted() const { return m_muted; }

    /** Position as a 0..SliderMax fraction of the duration. */
    int sliderValue() const;
    /** Convert a slider value back to a position in milliseconds. */
    qint64 seekTarget(int sliderValue) const;

private:
    qint64 m_durationMs = 0;
    qint64 m_positionMs = 0;
    bool m_playing = false;
    bool m_muted = false;
};

/** Opens a video in a separate system player. Candidate order matches Flutter. */
namespace ExternalPlayer {
QStringList candidates();
QString pickExecutable(const QStringList &present);
bool launch(const QString &path, QString *error = nullptr);
} // namespace ExternalPlayer
