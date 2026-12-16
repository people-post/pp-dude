#pragma once

#include "delivery/types/SyncStateTypes.h"

#include "common/Error.h"

#include <string>
#include "storage/types/Names.h"

namespace pp::dude::storage {

std::string PeerSyncPhaseToString(PeerSyncPhase phase);
PeerSyncPhase PeerSyncPhaseFromString(const std::string& value);

std::string PeerSyncStateToJson(const PeerSyncState& state);
Roe<PeerSyncState> PeerSyncStateFromJson(const std::string& json);

} // namespace pp::dude::storage
