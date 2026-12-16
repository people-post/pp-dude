#pragma once

#include <functional>
#include "platform/types/Names.h"

namespace pp::dude::platform {

/** What the system says about PP's use of the local network (iOS "Local Network" permission). */
enum class LocalNetworkAccess {
  Granted, // the system lets PP browse the local network (also: every platform without such a permission)
  Denied,  // the person said no (or turned it off in Settings)
  Unknown, // no decisive answer in time, or the system could not say
};

/**
 * Asks the system whether PP may use the local network. Asynchronous: `done` runs once, on the UI thread. On iOS the
 * first call raises the system's alert (so call it only when the person just asked for something that needs the local
 * network); once the person has refused, the answer is Denied at once, without an alert. Elsewhere it answers Granted.
 */
void ProbeLocalNetworkAccess(std::function<void(LocalNetworkAccess)> done);

/** Opens PP's page in the system Settings (iOS). False where there is no such page or nothing opened. */
bool OpenAppSettingsPage();

} // namespace pp::dude::platform
