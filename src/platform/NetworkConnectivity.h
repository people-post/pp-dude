#pragma once

#include "core/types/NetworkChange.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

/** Best-effort active transport; Unknown when not mobile or unavailable. */
NetworkTransport ActiveNetworkTransport();

} // namespace pp::dude::platform
