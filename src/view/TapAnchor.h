#pragma once

#include "view/ContextMenuHost.h"

#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class Element;
class Event;
} // namespace ui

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

/**
 * A pressed button, for the menu it opens: the point just above it (ShowActionsAbove) and the button itself (a card
 * on it). Valid while the press is handled only: the button is not kept.
 */
struct MenuButton {
  ui::Vector2i above;
  ui::Element* element = nullptr;
};

/** The element the tap's event is bound on (or its target). */
TapRect TapRectOf(ui::Event& ev);
/** MenuPositionBelowEvent as plain numbers, for the menu's owner outside the view. */
MenuAnchor MenuAnchorBelow(ui::Event& ev, float gap_px = 4.f);
/** The button the event is bound on, and the point above it (MenuPositionAboveEvent). */
MenuButton MenuButtonOf(ui::Event& ev, float gap_px = 4.f);
/** ContextMenuHost::ShowActionsPopoverLeftAligned on `button`: a card under it, or over it when `above`. */
void ShowCardOn(const MenuButton& button, std::vector<ContextMenuAction> actions, bool above);
/** ContextMenuHost::ShowActions at `at`. */
void ShowMenuAt(const MenuAnchor& at, std::vector<ContextMenuAction> actions, std::string title = {});

} // namespace pp::dude::view
