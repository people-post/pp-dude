// Android: no desktop file paste. Always "no files"; the kill switch is off.
#include "platform/ClipboardFiles.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

bool ClipboardImageQueryIsCheap() {
  return false;
}

bool ClipboardFilePasteEnabled() {
  return false;
}

bool ClipboardHasFiles() {
  return false;
}

std::vector<std::string> ReadClipboardFiles() {
  return {};
}

} // namespace pp::dude::platform
