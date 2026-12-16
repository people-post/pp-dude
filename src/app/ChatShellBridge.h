#pragma once

#include "view/ChatChromeSync.h"
#include "view/ChatSurfaceSnapshot.h"
#include "view/shell/ShellChromeApplyPorts.h"

namespace pbr {

class ChatShellBridge {
public:
  void BindApply(ShellChromeApplyPorts ports);
  void Clear();
  void OnSurface(const ChatSurfaceSnapshot& surface);

private:
  ChatShellProjection synced_{};
  ShellChromeApplyPorts apply_ports_;
};

} // namespace pbr
