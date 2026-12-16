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

} // namespace pp::dude::view
