#pragma once

#include "messaging/hub/ConversationsFacade.h"
#include "messaging/hub/ChatFiles.h"
#include "present/settings/StorageManagerPorts.h"

#include <functional>
#include <string>

namespace pbr {

/**
 * Me → Storage → Manage storage: its ports, filled from the messaging facade and the chats' files. `profile_data_dir`
 * is read when the usage is counted (the active profile's folder).
 */
StorageManagerPorts MakeStorageManagerPorts(ConversationsFacade& facade, ChatFiles& files,
                                            std::function<std::string()> profile_data_dir);

} // namespace pbr
