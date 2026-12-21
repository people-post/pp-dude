#pragma once

#include "view/chat/TranscriptMarkup.h"

#include "delivery/types/MessageRecordTypes.h"

#include <optional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * A node invite or a node payment that asks the person to act (pp-cpp-comms' node_invite family; node-screens ND004):
 * its card while it has buttons (Join / Not now, Pay…). None for an answered one or any other row: its line then.
 * `words`: the row's line as pp-cpp-comms words it (TranscriptFacts::control_line).
 */
std::optional<view::TranscriptActionCard> NodeChatCardOf(const ThreadMessage& message, const std::string& words);

} // namespace pp::dude::present
