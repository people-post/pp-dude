#pragma once

#include "view/chat/TranscriptMarkup.h"

#include "delivery/types/MessageRecordTypes.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * A node relay's row in the 1:1 chat (pp-cpp-comms' NodeRelayLines: the invite, the invitee's pay lines; node-screens
 * ND004), worded here from its data: a card while it asks the person to act (Join / Not now, Pay…), else its line.
 * None for any other row. `name_of(account)`: the name this device shows for an account ("" for none: its id short).
 * `now_ms`: Unix ms, for the days left of paid time.
 */
std::optional<view::TranscriptBody> NodeChatRowOf(const ThreadMessage& message,
                                                  const std::function<std::string(const std::string&)>& name_of,
                                                  int64_t now_ms);

/** "Paid time ends in N days" (N counted up), "… in 1 day", "Paid time ended". */
std::string PaidTimeEndsText(int64_t until_ms, int64_t now_ms);

} // namespace pp::dude::present
