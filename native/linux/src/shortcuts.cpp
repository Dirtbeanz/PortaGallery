#include "shortcuts.h"

#include "gridlayout.h"

Shortcuts::Result Shortcuts::resolve(int key, Qt::KeyboardModifiers modifiers,
                                     const Context &context)
{
    const Qt::KeyboardModifiers mods = modifiers & ~Qt::KeypadModifier;
    const bool ctrl = mods.testFlag(Qt::ControlModifier);
    const bool alt = mods.testFlag(Qt::AltModifier);
    const bool meta = mods.testFlag(Qt::MetaModifier);
    const bool shift = mods.testFlag(Qt::ShiftModifier);

    if (ctrl && !alt && !meta) {
        if (!shift && key == Qt::Key_F)
            return {Action::FocusSearch, 0};
        if (context.gridVisible) {
            // Ctrl++ usually arrives as Ctrl+Shift+= on a US keyboard.
            if (key == Qt::Key_Plus || key == Qt::Key_Equal)
                return {Action::ZoomIn, 0};
            if (!shift && key == Qt::Key_Minus)
                return {Action::ZoomOut, 0};
            if (!shift && key == Qt::Key_A && !context.textInputFocused)
                return {Action::SelectAll, 0};
        }
    }
    if (!ctrl && !alt && !meta && key == Qt::Key_Escape) {
        if (context.searchActive)
            return {Action::CloseSearch, 0};
        if (context.gridVisible && context.selectionActive)
            return {Action::ClearSelection, 0};
    }
    if (!ctrl && !alt && !meta && !shift && !context.textInputFocused && context.gridVisible
        && key == Qt::Key_Delete && context.selectionActive) {
        return {Action::TrashSelected, 0};
    }
    if (!ctrl && !alt && !meta && !shift && !context.textInputFocused && context.gridVisible
        && key >= Qt::Key_1 && key <= Qt::Key_5) {
        return {Action::SetZoom, key - Qt::Key_1};
    }
    return {};
}

int Shortcuts::zoomLevelAfter(const Result &result, int currentLevel)
{
    switch (result.action) {
    case Action::ZoomIn:
        return ZoomLevels::clamp(currentLevel + 1);
    case Action::ZoomOut:
        return ZoomLevels::clamp(currentLevel - 1);
    case Action::SetZoom:
        return ZoomLevels::clamp(result.zoomLevel);
    case Action::None:
    case Action::FocusSearch:
    case Action::CloseSearch:
    case Action::SelectAll:
    case Action::ClearSelection:
    case Action::TrashSelected:
        break;
    }
    return ZoomLevels::clamp(currentLevel);
}
