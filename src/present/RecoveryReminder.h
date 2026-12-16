#pragma once

#include <cstdint>
#include "present/types/Names.h"

namespace pp::dude::present {

/** The Chats page's "save your recovery phrase" card comes back once, this long after the first "Later". */
constexpr int64_t kRecoveryReminderRepeatMs = 7LL * 24 * 60 * 60 * 1000;

struct RecoveryReminderInput {
  /** This profile's identity is registered (DEV/DESIGN-register-later.md § 5): no account, no phrase to save yet. */
  bool registered = false;
  /** This device can show the phrase (a linked, non-admin device has none). */
  bool can_view_phrase = false;
  /** The phrase has been opened once (recovery_phrase_seen). */
  bool phrase_seen = false;
  /** How often "Later" was tapped, and when last. */
  int dismissals = 0;
  int64_t dismissed_ms = 0;
  int64_t now_ms = 0;
};

/** Shown until the phrase is opened; "Later" hides it, it returns once after 7 days, then never. */
inline bool ShouldShowRecoveryReminder(const RecoveryReminderInput& in) {
  if (!in.registered || !in.can_view_phrase || in.phrase_seen) {
    return false;
  }
  if (in.dismissals <= 0) {
    return true;
  }
  return in.dismissals == 1 && in.now_ms - in.dismissed_ms >= kRecoveryReminderRepeatMs;
}

} // namespace pp::dude::present
