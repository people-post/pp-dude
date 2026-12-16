#pragma once

#include "view/contacts/PeoplePickerSurfaceSnapshot.h"
#include "view/ShellChromeOp.h"
#include "view/types/Names.h"

namespace pp::dude::view {

struct PeoplePickerShellProjection {
  bool overlay_open = false;
};

PeoplePickerShellProjection ProjectPeoplePickerShell(const PeoplePickerSurfaceSnapshot& surface);
ShellChromeOp ClassifyPeoplePickerChromeUpdate(const PeoplePickerShellProjection& synced,
                                               const PeoplePickerShellProjection& next);

} // namespace pp::dude::view
