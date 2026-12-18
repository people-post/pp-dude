#pragma once

#include <optional>

namespace pp::dude::view {

/** The platform capture protection requested for this frame. */
struct SecureScreenDecision {
  bool secret = false;
  bool legible = false;
};

struct SecureScreenUpdate {
  std::optional<bool> secret;
  std::optional<bool> legible;
};

/** The last platform state we requested. Raises immediately; releases only after a foreground frame was presented. */
class SecureScreenLatch {
public:
  SecureScreenUpdate Update(const SecureScreenDecision wanted) {
    SecureScreenUpdate update;
    if (wanted.secret && !secret_) {
      secret_ = true;
      update.secret = true;
    }
    if (wanted.legible && !legible_) {
      legible_ = true;
      update.legible = true;
    }
    return update;
  }

  SecureScreenUpdate Presented(const SecureScreenDecision wanted, const bool present_succeeded,
                               const bool app_in_front) {
    SecureScreenUpdate update;
    if (!present_succeeded || !app_in_front) {
      return update;
    }
    if (!wanted.legible && legible_) {
      legible_ = false;
      update.legible = false;
    }
    if (!wanted.secret && secret_) {
      secret_ = false;
      update.secret = false;
    }
    return update;
  }

private:
  bool secret_ = false;
  bool legible_ = false;
};

/**
 * The switch governs the PIN gate and Account & security page. A visible recovery phrase remains protected even when
 * the switch is off. This policy is pure view logic; the app supplies the saved preference through a read-only port.
 */
inline SecureScreenDecision DecideSecureScreen(const bool pin_gate_active, const bool security_page,
                                               const bool recovery_phrase_shown, const bool protection_on) {
  const bool raw_secret = pin_gate_active || security_page;
  const bool legible = raw_secret && recovery_phrase_shown;
  return {.secret = raw_secret && (protection_on || legible), .legible = legible};
}

} // namespace pp::dude::view
