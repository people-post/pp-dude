#pragma once

#include "common/Error.h"

#include <cctype>
#include <string>
#include <string_view>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The developer log's line for one push binding run (messaging-ready's register_push, ConversationsFacade::
 * SyncPushDevices). Success is "ok or skipped": the library also succeeds when it did not try (nothing to bind), and
 * the two cannot be told apart. A failure gives a fixed reason word, the error's code and the HTTP status:
 *   no_token        "APNs token not available yet"            (IosPushDeviceRegistrar.mm)
 *   not_registered  "Account not registered on the relay"     (pp-cpp-comms PushDeviceCoordinator)
 *   unsupported     "Push tokens not supported on this platform" (pp-cpp-core IPushDeviceRegistrar)
 *   http            "<step> failed with status N", N 1–3 digits at the very end (pp-cpp-core's relay clients)
 *   other           anything else
 * The first three compare the whole text for equality, never a part of it. The error's text itself is never written:
 * it may carry an address, a token or a device id, and its wording is the library's.
 */
inline std::string PushRegisterLogText(const Roe<void>& result) {
  if (result) {
    return "push register: ok or skipped";
  }
  const Error& error = result.error();
  const std::string& message = error.message;
  std::string reason = "other";
  std::string http = "-";
  if (message == "APNs token not available yet") {
    reason = "no_token";
  } else if (message == "Account not registered on the relay") {
    reason = "not_registered";
  } else if (message == "Push tokens not supported on this platform") {
    reason = "unsupported";
  } else {
    // "… failed with status N": the digits end the text.
    constexpr std::string_view kStatus = " failed with status ";
    size_t digits = 0;
    while (digits < message.size() &&
           std::isdigit(static_cast<unsigned char>(message[message.size() - 1 - digits])) != 0) {
      ++digits;
    }
    const size_t head = message.size() - digits;
    if (digits >= 1 && digits <= 3 && head >= kStatus.size() &&
        std::string_view(message).substr(head - kStatus.size(), kStatus.size()) == kStatus) {
      reason = "http";
      http = message.substr(head);
    }
  }
  return "push register: failed reason=" + reason + " code=" + std::to_string(error.code) + " http=" + http;
}

} // namespace pp::dude::present
