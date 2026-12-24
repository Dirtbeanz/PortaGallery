#pragma once

#include <Qt>

/** Pure main-window keyboard shortcuts, matching the Flutter Linux shortcuts. */
namespace Shortcuts {

enum class Action {
    None,
    FocusSearch,
    CloseSearch,
    ZoomIn,
    ZoomOut,
    SetZoom,
    SelectAll,
    ClearSelection,
    TrashSelected,
};

struct Context {
    bool textInputFocused = false;
    bool gridVisible = false;
    bool searchActive = false;
    bool selectionActive = false;
};

struct Result {
    Action action = Action::None;
    int zoomLevel = 0;
    bool operator==(const Result &) const = default;
};

Result resolve(int key, Qt::KeyboardModifiers modifiers, const Context &context);
int zoomLevelAfter(const Result &result, int currentLevel);

} // namespace Shortcuts
