#include "viewerstate.h"

#include <QtTest>

class TestViewerState : public QObject {
    Q_OBJECT

private slots:
    void navigationWrapsAndClamps();
    void emptyViewerIgnoresNavigation();
    void zoomStepsAndClamps();
    void rotationNormalizes();
};

void TestViewerState::navigationWrapsAndClamps()
{
    ViewerState state(3);
    QCOMPARE(state.index(), 0);
    QVERIFY(state.next());
    QCOMPARE(state.index(), 1);
    QVERIFY(state.next());
    QCOMPARE(state.index(), 2);
    QVERIFY(state.next());
    QCOMPARE(state.index(), 0);
    QVERIFY(state.previous());
    QCOMPARE(state.index(), 2);
    state.setIndex(99);
    QCOMPARE(state.index(), 2);
    state.setIndex(-5);
    QCOMPARE(state.index(), 0);
    QVERIFY(state.last());
    QCOMPARE(state.index(), 2);
    QVERIFY(state.first());
    QCOMPARE(state.index(), 0);
    state.setCount(2);
    QCOMPARE(state.index(), 0);
    state.setIndex(1);
    state.setCount(1);
    QCOMPARE(state.index(), 0);
    state.setCount(4);
    state.setIndex(3);
    QCOMPARE(state.index(), 3);
}

void TestViewerState::emptyViewerIgnoresNavigation()
{
    ViewerState state(0);
    QVERIFY(!state.next());
    QVERIFY(!state.previous());
    QVERIFY(!state.first());
    QVERIFY(!state.last());
    QCOMPARE(state.index(), 0);
    state.setIndex(5);
    QCOMPARE(state.index(), 0);
}

void TestViewerState::zoomStepsAndClamps()
{
    ViewerState state(1);
    QCOMPARE(state.zoom(), 1.0);
    QVERIFY(!state.zoomOut());
    QCOMPARE(state.zoom(), 1.0);
    for (int i = 0; i < 20; i++)
        state.zoomIn();
    QCOMPARE(state.zoom(), 8.0);
    QVERIFY(!state.zoomIn());
    state.zoomOut();
    QCOMPARE(state.zoom(), 6.0);
    state.resetZoom();
    QCOMPARE(state.zoom(), 1.0);
}

void TestViewerState::rotationNormalizes()
{
    ViewerState state(1);
    QCOMPARE(state.rotationTurns(), 0);
    state.rotateRight();
    QCOMPARE(state.rotationTurns(), 1);
    state.rotateLeft();
    state.rotateLeft();
    QCOMPARE(state.rotationTurns(), 3);
    state.rotateRight();
    QCOMPARE(state.rotationTurns(), 0);
    QCOMPARE(ViewerState::normalizeQuarterTurns(-1), 3);
    QCOMPARE(ViewerState::normalizeQuarterTurns(4), 0);
    QCOMPARE(ViewerState::normalizeQuarterTurns(-5), 3);
    QCOMPARE(ViewerState::normalizeQuarterTurns(7), 3);
    state.setRotationTurns(5);
    QCOMPARE(state.rotationTurns(), 1);
    state.setRotationTurns(-1);
    QCOMPARE(state.rotationTurns(), 3);
}

QTEST_MAIN(TestViewerState)
#include "tst_viewerstate.moc"
