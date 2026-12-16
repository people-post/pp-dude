#pragma once

#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Which guest-key mints the AI home may start: one per user action, never a loop. An attempt is spent when it starts;
 * a profile reset forgets it (the new profile has no key yet, and an attempt of the old one says nothing about it); a
 * failure the banner shows reopens it only AFTER the banner was refreshed, so the retry waits for the next send tap /
 * unlock / config reload instead of running at once.
 */
class BriefMintGuard {
public:
  /** True: start a mint now (and the attempt is spent). False: one was tried and nothing reopened it. */
  bool Begin() {
    if (attempted_) {
      return false;
    }
    attempted_ = true;
    return true;
  }
  /** The profile's data was reset: the next profile mints for itself. */
  void Forget() { attempted_ = false; }
  /** The attempt ended with a failure the user was told about: the next user action may try once more. */
  void ReopenAfterShownFailure() { attempted_ = false; }
  /** The attempt ended for a reason that needs no mint (the network is quiet, nothing written): try again later. */
  void Reopen() { attempted_ = false; }
  bool Attempted() const { return attempted_; }

private:
  bool attempted_ = false;
};

} // namespace pp::dude::present
