#pragma once

#include "core/base/Secret.h"
#include "core/people/types/IdentityTypes.h"

#include <optional>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The anonymous AI guest key across an in-app profile reset (the gateway allows 5 mints per hour per IP: a reset must
 * not burn one). Memory only, never logged.
 *
 * Carried: the key an unregistered identity holds (no registered key beside it). Stored again: into the new profile's
 * identity once it exists and is still not registered; a restore or link brings its own registered key, so then the
 * carried copy is dropped.
 */
inline std::optional<SecretText> GuestKeyToCarry(const std::optional<LocalIdentity>& identity) {
  if (!identity || !identity->backend_llm_api_key.empty() || identity->backend_llm_guest_api_key.empty()) {
    return std::nullopt;
  }
  return identity->backend_llm_guest_api_key;
}

/** True when `carried` goes into the (new) identity: it exists, is not registered, and holds no key of its own. */
inline bool CarriedKeyFitsIdentity(const std::optional<LocalIdentity>& new_identity) {
  return new_identity && !new_identity->registered && new_identity->backend_llm_api_key.empty() &&
         new_identity->backend_llm_guest_api_key.empty();
}

} // namespace pp::dude::present
