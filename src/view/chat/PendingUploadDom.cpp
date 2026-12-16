#include "view/chat/PendingUploadDom.h"

#include "view/chat/TranscriptMarkup.h"

#include <ui/dom/Element.h>

namespace pp::dude::view {

bool DrawPendingProgress(ui::Element* root, const std::string& id, const int percent) {
  ui::Element* text = root ? root->GetElementById(PendingPercentElementId(id)) : nullptr;
  if (!text) {
    return false;
  }
  if (ui::Element* ring = root->GetElementById(PendingRingElementId(id));
      ring && kPendingProgressRing && !ring->IsClassSet("chat-pending-ring--spin")) {
    ring->SetProperty("decorator", PendingRingDecorator(percent));
  }
  text->SetInnerRML(PendingPercentText(percent));
  return true;
}

void DropPendingThumbnail(ui::Element* root, const std::string& id) {
  if (ui::Element* thumb = root ? root->GetElementById(PendingThumbElementId(id)) : nullptr) {
    if (ui::Element* parent = thumb->GetParentNode()) {
      (void)parent->RemoveChild(thumb);
    }
  }
}

} // namespace pp::dude::view
