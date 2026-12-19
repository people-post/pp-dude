#include "view/chat/DropPane.h"

#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include "view/types/Names.h"

namespace pp::dude::view {

bool DropPaneContains(ui::ElementDocument* document, const ColumnLayout column_layout, const int x, const int y) {
  if (!document) {
    return false;
  }
  // The wide layout's open conversation, or its AI home page (the AI tab with no conversation yet, a picture goes to
  // the assistant there); the phone's chat overlay.
  ui::Element* pane = nullptr;
  if (column_layout == ColumnLayout::Split) {
    pane = document->GetElementById("pane-chat");
    if (!pane || !pane->IsVisible()) {
      pane = document->GetElementById("pane-home");
    }
  } else {
    pane = document->GetElementById("shell-chat-overlay");
  }
  if (!pane || !pane->IsVisible()) {
    return false;
  }
  const ui::Vector2f origin = pane->GetAbsoluteOffset(ui::BoxArea::Border);
  const ui::Vector2f size = pane->GetBox().GetSize(ui::BoxArea::Border);
  const float fx = static_cast<float>(x);
  const float fy = static_cast<float>(y);
  return fx >= origin.x && fx < origin.x + size.x && fy >= origin.y && fy < origin.y + size.y;
}

} // namespace pp::dude::view
