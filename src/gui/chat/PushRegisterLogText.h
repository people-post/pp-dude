#pragma once

#include "common/Error.h"

#include <cctype>
#include <string>
#include <string_view>
#include "common/PbrCompat.h"

namespace pbr {

/**
 * The developer log's line for one push binding run (messaging-ready's register_push, ConversationsFacade::
 * SyncPushDevices). Success is "ok or skipped": the library also succeeds when it did not try (nothing to bind), and
 * the two cannot be told apart. A failure gives the error's code and the HTTP status the library put in its text
 * ("… failed with status N"), or "-" when there is none. The error's text itself is never written: it may carry an
 * address, a token or a device id, and its wording is the library's.
 */
inline std::string PushRegisterLogText(const Roe<void>& result) {
  if (result) {
    return "push register: ok or skipped";
  }
  const Error& error = result.error();
  std::string http = "-";
  constexpr std::string_view kStatus = "status ";
  const std::string& message = error.message;
  if (const size_t at = message.find(kStatus); at != std::string::npos) {
    size_t end = at + kStatus.size();
    while (end < message.size() && std::isdigit(static_cast<unsigned char>(message[end]))) {
      ++end;
    }
    const size_t digits = end - (at + kStatus.size());
    if (digits >= 1 && digits <= 3) {
      http = message.substr(at + kStatus.size(), digits);
    }
  }
  return "push register: failed code=" + std::to_string(error.code) + " http=" + http;
}

} // namespace pbr
