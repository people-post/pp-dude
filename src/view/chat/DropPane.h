#pragma once

#include "view/ShellTypes.h"
#include "view/types/Names.h"

namespace ui {
class ElementDocument;
}

namespace pp::dude::view {

/**
 * Is the point `x`, `y` (UI coordinates, see DropPointToUi) inside the open chat's own pane in `document` (DEV/PLAN-desktop-drop-paste.md, C): the wide
 * layout's conversation column (`pane-chat`) or the narrow layout's chat page (`shell-chat-overlay`, absent while the
 * list shows). The left / top edge is inside, the right / bottom edge is not. False: no document, no such pane, or it
 * is not shown.
 */
bool DropPaneContains(ui::ElementDocument* document, ColumnLayout column_layout, int x, int y);

} // namespace pp::dude::view
