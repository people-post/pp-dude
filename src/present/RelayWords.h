#pragma once

#include <cstdint>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

// The words a relay's numbers take, wherever they show: the settings and node pages, and the chat's node rows.

/** "2027-03-01" of a Unix ms time (UTC: the day an invite or registration ends). */
std::string NodeRelayDay(int64_t unix_ms);

/** "500 Credits": an amount in whole Credits. */
std::string RelayCreditsText(uint64_t amount);

/** "1.2 GB", "340 MB", "12 KB", "512 B": a size in bytes, one decimal below 10 of a unit. */
std::string ByteSizeText(uint64_t bytes);

} // namespace pp::dude::present
