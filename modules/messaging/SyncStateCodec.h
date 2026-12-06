#pragma once

#include "delivery/types/SyncStateTypes.h"

#include "common/Error.h"

#include <string>
#include "messaging/types/Names.h"

namespace pp::messaging {

std::string PeerSyncPhaseToString(PeerSyncPhase phase);
PeerSyncPhase PeerSyncPhaseFromString(const std::string& value);

std::string PeerSyncStateToJson(const PeerSyncState& state);
Roe<PeerSyncState> PeerSyncStateFromJson(const std::string& json);

} // namespace pp::messaging
