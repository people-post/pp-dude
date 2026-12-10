#pragma once

#include "foundation/platform/LocalNetworkAccess.h"

#include <optional>

namespace pbr {

/**
 * The decision rules of the iOS local-network probe (LocalNetworkAccess_Ios.mm), kept free of Network.framework so a
 * test can feed it fake events. Everything is counted in milliseconds of foreground time (the system's own alert takes
 * the app out of the foreground and must not run the clocks).
 *
 *   - A browse result for PP's Bonjour type (our own short-lived advertisement, or a friend's device) proves the
 *     permission: Granted. The browser or listener merely reaching `ready` proves nothing: iOS starts both before it
 *     has looked at the permission, so `ready` is never an answer.
 *   - A "policy denied" error from the browser or the listener is a refusal. It counts once it has stood for
 *     kDeniedSettleMs of foreground time (a refusal reported at once is still a refusal, it only waits for the
 *     alert's absence), and a result arriving first beats it.
 *   - Any other browser failure, or kTimeoutActiveMs of foreground time without an answer: Unknown.
 */
class LocalNetworkProbeRules {
public:
  static constexpr int kTickMs = 500;
  static constexpr int kTimeoutActiveMs = 10000;
  static constexpr int kTimeoutTotalMs = 120000;
  static constexpr int kDeniedSettleMs = 1500;

  /** A browse result was reported (any service of the type). */
  void OnBrowseResult() { Decide(LocalNetworkAccess::Granted); }

  /** The browser or the listener reported a policy-denied error (in `waiting` or `failed`). */
  void OnPolicyDenied() {
    if (!denied_) {
      denied_ = true;
      denied_at_active_ms_ = active_ms_;
    }
  }

  /** The browser failed with something other than a refusal. */
  void OnOtherBrowserFailure() { Decide(LocalNetworkAccess::Unknown); }

  /** One tick of kTickMs; `app_active` is whether the app was in the foreground. The answer once there is one. */
  std::optional<LocalNetworkAccess> OnTick(const bool app_active) {
    if (decision_) {
      return decision_;
    }
    total_ms_ += kTickMs;
    if (app_active) {
      active_ms_ += kTickMs;
      if (denied_ && active_ms_ - denied_at_active_ms_ >= kDeniedSettleMs) {
        Decide(LocalNetworkAccess::Denied);
        return decision_;
      }
    }
    if (active_ms_ >= kTimeoutActiveMs || total_ms_ >= kTimeoutTotalMs) {
      Decide(LocalNetworkAccess::Unknown);
    }
    return decision_;
  }

  std::optional<LocalNetworkAccess> Decision() const { return decision_; }

private:
  void Decide(const LocalNetworkAccess result) {
    if (!decision_) {
      decision_ = result;
    }
  }

  std::optional<LocalNetworkAccess> decision_;
  bool denied_ = false;
  int active_ms_ = 0;
  int total_ms_ = 0;
  int denied_at_active_ms_ = 0;
};

} // namespace pbr
