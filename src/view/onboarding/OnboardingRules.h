#pragma once

#include <string>
#include "view/types/Names.h"

namespace pp::dude::view {

/**
 * The new-account page: the name only (DEV/DESIGN-register-later.md § 3). It opens from the account card's "New
 * account", never by itself after the unlock. Pure rules (no RmlUi, no storage).
 */
enum class OnboardingStep { None, Name };

struct OnboardingFacts {
  /** Vault unlocked and the identity loaded. */
  bool identity_ready = false;
  /** Registered on the network (account set up). */
  bool registered = false;
};

/**
 * Where the page starts, or None when it must not show: never before the identity is ready; a registered account has
 * nothing to ask (and "New account" is refused for it). Whether setup was marked done before does not matter: an
 * identity that is not registered may always make its account.
 */
inline OnboardingStep OnboardingStartStep(const OnboardingFacts& facts) {
  if (!facts.identity_ready || facts.registered) {
    return OnboardingStep::None;
  }
  return OnboardingStep::Name;
}

inline const char* OnboardingStepKey(const OnboardingStep step) {
  switch (step) {
    case OnboardingStep::Name:
      return "name";
    case OnboardingStep::None:
      break;
  }
  return "";
}

/**
 * What the name field starts with: a fresh identity carries the placeholder nickname "user" (IdentityStore), which must
 * not look like a typed name (everyone would stay "user"); the field starts empty so its grey hint shows.
 */
inline std::string OnboardingNameFieldStart(const std::string& stored_nickname) {
  return stored_nickname == "user" ? std::string() : stored_nickname;
}

/** Nothing but whitespace (or nothing) typed: the Register button stays off. */
inline bool OnboardingNameIsBlank(const std::string& typed) {
  return typed.find_first_not_of(" \t\r\n") == std::string::npos;
}

} // namespace pp::dude::view
