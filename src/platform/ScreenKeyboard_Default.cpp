#include "platform/ScreenKeyboard.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

bool WatchScreenKeyboard(std::function<void()> /*on_change*/) {
  return false;
}

int ScreenKeyboardHeight() {
  return 0;
}

bool SoftKeyboardShowing() {
  return false;
}

std::string TakeScreenKeyboardEvents() {
  return {};
}

std::string DescribeScreenKeyboard() {
  return {};
}

} // namespace pp::dude::platform
