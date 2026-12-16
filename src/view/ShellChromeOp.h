#pragma once

#include "view/types/Names.h"

namespace pp::dude::view {

/** Shared chrome apply ops for surface→shell bridges (contacts / chat / people-picker). */
enum class ShellChromeOp {
  None,
  DirtyNav,
  SyncLayout,
};

} // namespace pp::dude::view
