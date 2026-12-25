#pragma once

#include "common/Error.h"

#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The words for a failed link (multi-device M027): a code that is not a link code, a reply for another device, one
 * whose time ran out, or one made by a newer app. Empty for any other error (the caller's own words).
 * `on_new_device`: the new device reading the main device's reply (else the main device reading the new one's code);
 * there, too, a device that already holds another account (AccountImportErrorText).
 */
std::string LinkErrorText(const Error& error, bool on_new_device);

/**
 * The words for an account that could not come onto this device, by a link or a recovery phrase: this device already
 * holds another one, or the network failed on the way. Empty for any other error (the caller's own words; a wrong
 * PIN's are the PIN screen's).
 */
std::string AccountImportErrorText(const Error& error);

} // namespace pp::dude::present
