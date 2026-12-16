#pragma once

#include "view/ShellChromeOp.h"

#include <functional>
#include <string>

namespace pbr {

/**
 * Apply shell chrome ops on ShellHost. Used by app-owned *ShellBridge translators,
 * not by presenters.
 */
struct ShellChromeApplyPorts {
  std::function<void(ShellChromeOp)> apply;
};

} // namespace pbr
