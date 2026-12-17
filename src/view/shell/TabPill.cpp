#include "view/shell/TabPill.h"

namespace pp::dude::view {
namespace {

constexpr const char* kPillId = "shell-nav-pill"; // nav_rail.rml, the phone branch

ui::Element* Pill(ui::Element* document) {
  return document ? document->GetElementById(kPillId) : nullptr;
}

} // namespace

bool TabPill::OnBarMounted(ui::Element* document, const std::string& tab) {
  ui::Element* pill = Pill(document);
  if (!pill) {
    return false;
  }
  // Placed before the engine styles it, so only the "from" class can move it: that class goes in OnFrame.
  pill->SetClass("shell-nav-pill--at-" + tab, true);
  if (const std::string from = slide_.OnBarDrawn(tab); !from.empty()) {
    pill->SetClass("shell-nav-pill--from-" + from, true);
  }
  return slide_.Waiting();
}

bool TabPill::OnFrame(ui::Element* document) {
  if (const std::string from = slide_.OnFrame(); !from.empty()) {
    if (ui::Element* pill = Pill(document)) {
      pill->SetClass("shell-nav-pill--from-" + from, false); // the class change slides it (components.rcss)
    }
  }
  return slide_.Waiting();
}

} // namespace pp::dude::view
