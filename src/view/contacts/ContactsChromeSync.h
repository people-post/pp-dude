#pragma once

#include "view/contacts/ContactsSurfaceSnapshot.h"
#include "view/ShellChromeOp.h"
#include "view/types/Names.h"

namespace pp::dude::view {

/**
 * Shell-facing projection derived from ContactsSurfaceSnapshot.
 * Only these fields affect window chrome.
 */
struct ContactsShellProjection {
  bool detail_open = false;
  int contacts_unread = 0;
};

/** Surface snapshot → shell projection (no ShellHost). */
ContactsShellProjection ProjectContactsShell(const ContactsSurfaceSnapshot& surface);

/** Pure gate: structural detail → SyncLayout; unread → DirtyNav. */
ShellChromeOp ClassifyContactsChromeUpdate(const ContactsShellProjection& synced, const ContactsShellProjection& next);

} // namespace pp::dude::view
