#pragma once

#include "view/ChatSurfaceSnapshot.h"
#include "view/ShellChromeOp.h"
#include "view/types/Names.h"

namespace pp::dude::view {

struct ChatShellProjection {
  bool has_active_thread = false;
  int sessions_unread = 0;
};

ChatShellProjection ProjectChatShell(const ChatSurfaceSnapshot& surface);
ShellChromeOp ClassifyChatChromeUpdate(const ChatShellProjection& synced, const ChatShellProjection& next);

} // namespace pp::dude::view
