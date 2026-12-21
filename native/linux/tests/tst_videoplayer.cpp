#include "videoplayer.h"

#include <QtTest>

class TestVideoPlayer : public QObject {
    Q_OBJECT

private slots:
    void formatsTime();
    void playbackStateTracksPosition();
    void playbackStateTracksFlags();
    void externalPlayerPicksFirstCandidate();
};

void TestVideoPlayer::formatsTime()
{
    QCOMPARE(VideoPlayback::formatTime(0), QStringLiteral("00:00"));
    QCOMPARE(VideoPlayback::formatTime(-5000), QStringLiteral("00:00"));
    QCOMPARE(VideoPlayback::formatTime(999), QStringLiteral("00:00"));
    QCOMPARE(VideoPlayback::formatTime(59000), QStringLiteral("00:59"));
    QCOMPARE(VideoPlayback::formatTime(61000), QStringLiteral("01:01"));
    QCOMPARE(VideoPlayback::formatTime(3600000), QStringLiteral("1:00:00"));
    QCOMPARE(VideoPlayback::formatTime(3665000), QStringLiteral("1:01:05"));
}

void TestVideoPlayer::playbackStateTracksPosition()
{
    PlaybackState state;
    QCOMPARE(state.duration(), 0);
    QVERIFY(!state.hasDuration());
    QCOMPARE(state.position(), 0);
    QCOMPARE(state.sliderValue(), 0);
    QCOMPARE(state.seekTarget(500), 0);

    state.setDuration(-100);
    QCOMPARE(state.duration(), 0);
    state.setDuration(100000);
    QVERIFY(state.hasDuration());
    state.setPosition(25000);
    QCOMPARE(state.sliderValue(), 250);
    QCOMPARE(state.seekTarget(250), 25000);
    QCOMPARE(state.seekTarget(-10), 0);
    QCOMPARE(state.seekTarget(2000), 100000);

    state.setPosition(200000);
    QCOMPARE(state.position(), 100000);
    state.setPosition(-50);
    QCOMPARE(state.position(), 0);

    state.setDuration(50000);
    state.setPosition(40000);
    state.setDuration(20000);
    QCOMPARE(state.position(), 20000);
    state.setDuration(0);
    QCOMPARE(state.sliderValue(), 0);
}

void TestVideoPlayer::playbackStateTracksFlags()
{
    PlaybackState state;
    QVERIFY(!state.playing());
    QVERIFY(!state.muted());
    state.setPlaying(true);
    QVERIFY(state.playing());
    state.setPlaying(false);
    QVERIFY(!state.playing());
    state.setMuted(true);
    QVERIFY(state.muted());
    state.setMuted(false);
    QVERIFY(!state.muted());
}

void TestVideoPlayer::externalPlayerPicksFirstCandidate()
{
    const QStringList candidates = ExternalPlayer::candidates();
    QCOMPARE(candidates.first(), QStringLiteral("mpv"));
    QVERIFY(candidates.contains(QStringLiteral("vlc")));
    QVERIFY(candidates.contains(QStringLiteral("totem")));
    QCOMPARE(ExternalPlayer::pickExecutable(
                 {QStringLiteral("totem"), QStringLiteral("mpv"), QStringLiteral("vlc")}),
             QStringLiteral("mpv"));
    QCOMPARE(ExternalPlayer::pickExecutable({QStringLiteral("vlc"), QStringLiteral("totem")}),
             QStringLiteral("vlc"));
    QCOMPARE(ExternalPlayer::pickExecutable({QStringLiteral("celluloid")}),
             QStringLiteral("celluloid"));
    QVERIFY(ExternalPlayer::pickExecutable({QStringLiteral("firefox")}).isEmpty());
    QVERIFY(ExternalPlayer::pickExecutable({}).isEmpty());
}

QTEST_MAIN(TestVideoPlayer)
#include "tst_videoplayer.moc"
