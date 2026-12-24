#include "shortcuts.h"

#include <QtTest>

class TestShortcuts : public QObject {
    Q_OBJECT

private slots:
    void resolvesSearchAndEscape();
    void resolvesZoomInAndOut();
    void resolvesZoomLevelDigits();
    void resolvesSelectionShortcuts();
    void ignoresUnrelatedKeys();
    void zoomLevelAfterClamps();
};

static Shortcuts::Context gridContext()
{
    Shortcuts::Context context;
    context.gridVisible = true;
    return context;
}

void TestShortcuts::resolvesSearchAndEscape()
{
    Shortcuts::Context context;
    context.gridVisible = false;
    context.textInputFocused = true;
    Shortcuts::Result result =
        Shortcuts::resolve(Qt::Key_F, Qt::ControlModifier, context);
    QCOMPARE(result.action, Shortcuts::Action::FocusSearch);
    QCOMPARE(result.zoomLevel, 0);

    context.gridVisible = true;
    context.searchActive = true;
    context.textInputFocused = false;
    result = Shortcuts::resolve(Qt::Key_Escape, Qt::NoModifier, context);
    QCOMPARE(result.action, Shortcuts::Action::CloseSearch);

    context.searchActive = false;
    QCOMPARE(Shortcuts::resolve(Qt::Key_Escape, Qt::NoModifier, context).action,
             Shortcuts::Action::None);
    context.searchActive = true;
    context.textInputFocused = true;
    QCOMPARE(Shortcuts::resolve(Qt::Key_Escape, Qt::NoModifier, context).action,
             Shortcuts::Action::CloseSearch);

    QCOMPARE(Shortcuts::resolve(Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier, context).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_F, Qt::ControlModifier | Qt::AltModifier, context).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_F, Qt::AltModifier, context).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_Escape, Qt::ControlModifier, context).action,
             Shortcuts::Action::None);
}

void TestShortcuts::resolvesZoomInAndOut()
{
    const Shortcuts::Context grid = gridContext();
    QCOMPARE(Shortcuts::resolve(Qt::Key_Plus, Qt::ControlModifier | Qt::ShiftModifier, grid).action,
             Shortcuts::Action::ZoomIn);
    QCOMPARE(Shortcuts::resolve(Qt::Key_Equal, Qt::ControlModifier, grid).action,
             Shortcuts::Action::ZoomIn);
    QCOMPARE(Shortcuts::resolve(Qt::Key_Plus,
                                Qt::ControlModifier | Qt::ShiftModifier | Qt::KeypadModifier, grid)
                 .action,
             Shortcuts::Action::ZoomIn);
    QCOMPARE(Shortcuts::resolve(Qt::Key_Minus, Qt::ControlModifier, grid).action,
             Shortcuts::Action::ZoomOut);

    QCOMPARE(Shortcuts::resolve(Qt::Key_Minus, Qt::ControlModifier | Qt::ShiftModifier, grid).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_Plus, Qt::NoModifier, grid).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_Equal, Qt::ControlModifier | Qt::AltModifier, grid).action,
             Shortcuts::Action::None);

    Shortcuts::Context hidden;
    hidden.gridVisible = false;
    QCOMPARE(Shortcuts::resolve(Qt::Key_Plus, Qt::ControlModifier | Qt::ShiftModifier, hidden).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_Minus, Qt::ControlModifier, hidden).action,
             Shortcuts::Action::None);

    Shortcuts::Context typing = grid;
    typing.textInputFocused = true;
    QCOMPARE(Shortcuts::resolve(Qt::Key_Plus, Qt::ControlModifier | Qt::ShiftModifier, typing).action,
             Shortcuts::Action::ZoomIn);
}

void TestShortcuts::resolvesZoomLevelDigits()
{
    const Shortcuts::Context grid = gridContext();
    for (int digit = 1; digit <= 5; digit++) {
        const Shortcuts::Result result =
            Shortcuts::resolve(Qt::Key_1 + digit - 1, Qt::NoModifier, grid);
        QCOMPARE(result.action, Shortcuts::Action::SetZoom);
        QCOMPARE(result.zoomLevel, digit - 1);
    }
    const Shortcuts::Result keypad = Shortcuts::resolve(Qt::Key_2, Qt::KeypadModifier, grid);
    QCOMPARE(keypad.action, Shortcuts::Action::SetZoom);
    QCOMPARE(keypad.zoomLevel, 1);

    Shortcuts::Context typing = grid;
    typing.textInputFocused = true;
    QCOMPARE(Shortcuts::resolve(Qt::Key_1, Qt::NoModifier, typing).action,
             Shortcuts::Action::None);

    Shortcuts::Context hidden;
    hidden.gridVisible = false;
    QCOMPARE(Shortcuts::resolve(Qt::Key_1, Qt::NoModifier, hidden).action,
             Shortcuts::Action::None);

    QCOMPARE(Shortcuts::resolve(Qt::Key_1, Qt::ControlModifier, grid).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_1, Qt::AltModifier, grid).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_1, Qt::ShiftModifier, grid).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_0, Qt::NoModifier, grid).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_6, Qt::NoModifier, grid).action,
             Shortcuts::Action::None);
}

void TestShortcuts::resolvesSelectionShortcuts()
{
    const Shortcuts::Context grid = gridContext();
    QCOMPARE(Shortcuts::resolve(Qt::Key_A, Qt::ControlModifier, grid).action,
             Shortcuts::Action::SelectAll);
    QCOMPARE(Shortcuts::resolve(Qt::Key_A, Qt::ControlModifier | Qt::ShiftModifier, grid).action,
             Shortcuts::Action::None);

    Shortcuts::Context typing = grid;
    typing.textInputFocused = true;
    QCOMPARE(Shortcuts::resolve(Qt::Key_A, Qt::ControlModifier, typing).action,
             Shortcuts::Action::None);

    Shortcuts::Context selected = grid;
    selected.selectionActive = true;
    QCOMPARE(Shortcuts::resolve(Qt::Key_Escape, Qt::NoModifier, selected).action,
             Shortcuts::Action::ClearSelection);
    QCOMPARE(Shortcuts::resolve(Qt::Key_Delete, Qt::NoModifier, selected).action,
             Shortcuts::Action::TrashSelected);

    Shortcuts::Context searching = selected;
    searching.searchActive = true;
    QCOMPARE(Shortcuts::resolve(Qt::Key_Escape, Qt::NoModifier, searching).action,
             Shortcuts::Action::CloseSearch);

    Shortcuts::Context noSelection = grid;
    QCOMPARE(Shortcuts::resolve(Qt::Key_Escape, Qt::NoModifier, noSelection).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_Delete, Qt::NoModifier, noSelection).action,
             Shortcuts::Action::None);

    Shortcuts::Context hidden = selected;
    hidden.gridVisible = false;
    QCOMPARE(Shortcuts::resolve(Qt::Key_Escape, Qt::NoModifier, hidden).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_Delete, Qt::NoModifier, hidden).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_A, Qt::ControlModifier, hidden).action,
             Shortcuts::Action::None);
}

void TestShortcuts::ignoresUnrelatedKeys()
{
    const Shortcuts::Context grid = gridContext();
    for (int key : {Qt::Key_A, Qt::Key_I, Qt::Key_R, Qt::Key_Space, Qt::Key_Left,
                    Qt::Key_Right, Qt::Key_F5}) {
        QCOMPARE(Shortcuts::resolve(key, Qt::NoModifier, grid).action,
                 Shortcuts::Action::None);
    }
    QCOMPARE(Shortcuts::resolve(Qt::Key_I, Qt::ControlModifier, grid).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_F5, Qt::NoModifier, grid).action,
             Shortcuts::Action::None);
    QCOMPARE(Shortcuts::resolve(Qt::Key_R, Qt::ControlModifier, grid).action,
             Shortcuts::Action::None);
}

void TestShortcuts::zoomLevelAfterClamps()
{
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::ZoomIn, 0}, 0), 1);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::ZoomIn, 0}, 3), 4);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::ZoomIn, 0}, 4), 4);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::ZoomOut, 0}, 1), 0);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::ZoomOut, 0}, 0), 0);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::SetZoom, 2}, 0), 2);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::SetZoom, 9}, 0), 4);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::SetZoom, -1}, 2), 0);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::None, 0}, 2), 2);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::FocusSearch, 0}, 2), 2);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::CloseSearch, 0}, 2), 2);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::SelectAll, 0}, 2), 2);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::ClearSelection, 0}, 2), 2);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::TrashSelected, 0}, 2), 2);
    QCOMPARE(Shortcuts::zoomLevelAfter({Shortcuts::Action::None, 0}, 99), 4);
}

QTEST_MAIN(TestShortcuts)
#include "tst_shortcuts.moc"
