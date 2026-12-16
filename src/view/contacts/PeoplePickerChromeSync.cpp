#include "view/contacts/PeoplePickerChromeSync.h"
#include "view/types/Names.h"

namespace pp::dude::view {

PeoplePickerShellProjection ProjectPeoplePickerShell(const PeoplePickerSurfaceSnapshot& surface) {
  PeoplePickerShellProjection projection;
  projection.overlay_open = surface.overlay_open;
  return projection;
}

ShellChromeOp ClassifyPeoplePickerChromeUpdate(const PeoplePickerShellProjection& synced,
                                               const PeoplePickerShellProjection& next) {
  if (synced.overlay_open != next.overlay_open) {
    return ShellChromeOp::SyncLayout;
  }
  return ShellChromeOp::None;
}

} // namespace pp::dude::view
