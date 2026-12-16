#pragma once

#include "view/ShellChromeOp.h"

#include <functional>
#include <string>
#include "view/types/Names.h"

namespace pp::dude::view {

/**
 * Apply shell chrome ops on ShellHost. Used by app-owned *ShellBridge translators,
 * not by presenters.
 */
struct ShellChromeApplyPorts {
  std::function<void(ShellChromeOp)> apply;
};

} // namespace pp::dude::view
