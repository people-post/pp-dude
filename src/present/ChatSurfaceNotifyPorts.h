#pragma once

#include "view/ChatSurfaceSnapshot.h"

#include <functional>
#include "present/types/Names.h"

namespace pp::dude::present {

struct ChatSurfaceNotifyPorts {
  std::function<void(const ChatSurfaceSnapshot&)> push_surface;
};

} // namespace pp::dude::present
