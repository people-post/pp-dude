#pragma once

#include "common/Error.h"

#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/** What the user reads for `err` (AppError::Display). */
std::string UserErrorText(const Error& err);
/**
 * `UserErrorText`, except that while the device is offline a failure that never got an answer from the server
 * (a Network error that is not an HTTP response) says so plainly instead of naming a guessed cause.
 */
std::string UserErrorText(const Error& err, bool device_offline);
/**
 * An attachment send that failed. `offline_stop`: the app itself stopped the transfer because the device had been
 * offline for a while (its progress answered "stop", which the HTTP layer reports as a cancelled request): "No
 * network connection…". Otherwise `UserErrorText(err, device_offline)` — only network-shaped failures say "offline";
 * local ones (storage, shutting down) and errors with their own words keep them.
 */
std::string AttachmentFailureText(const Error& err, bool device_offline, bool offline_stop);
/** Shows `err`'s text as a failure pill (UserFeedback::Fail) and returns it, for a status line. */
std::string FailWithError(const Error& err);

} // namespace pp::dude::present
