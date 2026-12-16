#include "view/TapAnchor.h"

#include <ui/dom/Element.h>
#include <ui/dom/Event.h>

#include <utility>

namespace pp::dude::view {

TapRect TapRectOf(ui::Event& ev) {
  ui::Element* target = ev.GetCurrentElement();
  if (!target) {
    target = ev.GetTargetElement();
  }
  if (!target) {
    return {};
  }
  const ui::Vector2f offset = target->GetAbsoluteOffset(ui::BoxArea::Border);
  const ui::Vector2f size = target->GetBox().GetSize(ui::BoxArea::Border);
  return {offset.x, offset.y, size.x, size.y};
}

MenuAnchor MenuAnchorBelow(ui::Event& ev, const float gap_px) {
  const ui::Vector2i at = MenuPositionBelowEvent(ev, gap_px);
  return {at.x, at.y};
}

MenuButton MenuButtonOf(ui::Event& ev, const float gap_px) {
  return {.above = MenuPositionAboveEvent(ev, gap_px), .element = ev.GetCurrentElement()};
}

void ShowCardOn(const MenuButton& button, std::vector<ContextMenuAction> actions, const bool above) {
  ContextMenuHost::Instance().ShowActionsPopoverLeftAligned(button.element, std::move(actions), {}, above);
}

void ShowMenuAt(const MenuAnchor& at, std::vector<ContextMenuAction> actions, std::string title) {
  ContextMenuHost::Instance().ShowActions(ui::Vector2i(at.x, at.y), std::move(actions), {}, std::move(title));
}

} // namespace pp::dude::view
