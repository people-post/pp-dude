#pragma once

#include "view/contacts/ContactsSurfaceSnapshot.h"

#include <functional>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Contacts surface → composition-root notify. Application fills from ContactsShellBridge.
 * Clear via BindSurfaceNotify({}). Controller must not see shell chrome apply types.
 */
struct ContactsSurfaceNotifyPorts {
  std::function<void(const ContactsSurfaceSnapshot&)> push_surface;
};

} // namespace pp::dude::present
