#include "view/Clipboard.h"

#include <ui/base/SystemInterface.h>

namespace pp::dude::view {

bool CopyToClipboard(const std::string& text) {
  ui::SystemInterface* system = ui::GetSystemInterface();
  if (!system) {
    return false;
  }
  system->SetClipboardText(text);
  return true;
}

std::string PasteFromClipboard() {
  ui::String text;
  if (ui::SystemInterface* system = ui::GetSystemInterface()) {
    system->GetClipboardText(text);
  }
  return text;
}

} // namespace pp::dude::view
