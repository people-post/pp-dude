#pragma once

#include "calls/CallStores.h"
#include "content/types/IObjectIndex.h"
#include "messaging/ProfileStores.h"

#include <memory>
#include <string>
#include "storage/types/Names.h"

namespace pp::dude::storage {

/**
 * The app's storage (CR024): a profile's stores on its database, profile.db and the per-thread files. Nothing is
 * opened here: the database opens when the profile is unlocked (the thread store gets the data key, D105) —
 * created, or an older one brought to the current schema — before any other store may touch it, so none meets an
 * old one. The app's profile session opens a profile on it (`ProfileData::Open`, ProductStack::OpenProfile).
 */
Roe<ProfileStores> OpenSqliteProfileStores(const std::string& profile_data_dir, const std::string& profile_id);

/**
 * The profile's content index (CR024 stage 4), `object_index.db` beside the profile database. The app hands this to
 * the profile session (`ProfileData::Open`), which builds the profile's content store on it.
 */
std::unique_ptr<IObjectIndex> OpenSqliteObjectIndex(const std::string& profile_data_dir);

/** A profile's call stores on its database (CR024 stage 3), for the calls stack (`CallStack::InitializeStores`). */
/** The profile database of the profile at `profile_data_dir` (profile.db: the profile stores' and the calls'). */
std::string SqliteProfileDbPath(const std::string& profile_data_dir);
Roe<CallStores> OpenSqliteCallStores(const std::string& profile_db_path, const std::string& profile_id);

} // namespace pp::dude::storage
