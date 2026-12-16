#pragma once

#include "view/ContextMenuHost.h"

#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class Event;
}

namespace pp::dude::view {

/** The tapped element's border box in window pixels (origin top-left); all zero when unknown (the window centre). */
struct TapRect {
  float x = 0.f;
  float y = 0.f;
  float w = 0.f;
  float h = 0.f;
};

/** Where a tap's menu opens: under the tapped element, in context pixels. */
struct MenuAnchor {
  int x = 0;
  int y = 0;
};

/** The element the tap's event is bound on (or its target). */
TapRect TapRectOf(ui::Event& ev);
/** MenuPositionBelowEvent as plain numbers, for the menu's owner outside the view. */
MenuAnchor MenuAnchorBelow(ui::Event& ev, float gap_px = 4.f);
/** ContextMenuHost::ShowActions at `at`. */
void ShowMenuAt(const MenuAnchor& at, std::vector<ContextMenuAction> actions, std::string title = {});

} // namespace pp::dude::view
