#pragma once

#include "view/types/Names.h"

namespace pp::dude::view {

struct ChatSurfaceSnapshot {
  bool has_active_thread = false;
  int sessions_unread = 0;
};

} // namespace pp::dude::view
