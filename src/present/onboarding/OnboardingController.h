#pragma once

#include "present/onboarding/OnboardingPorts.h"
#include "view/onboarding/OnboardingPage.h"

#include <string>
#include "present/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::present {

/**
 * The new-account page (DEV/DESIGN-register-later.md § 3): the name, then the registration; "Back" leaves it with no
 * account. Opened by the account card's "New account" (Start), never by itself. It drives OnboardingPage; everything it
 * does goes through OnboardingPorts.
 */
class OnboardingController {
public:
  OnboardingController();

  void BindPorts(OnboardingPorts ports);
  bool RegisterModel(ui::Context* context);

  /**
   * "New account": the name page, for an identity that is ready and not registered (OnboardingStartStep); false
   * (nothing shown) otherwise — a registered identity never gets it.
   */
  bool Start();
  /**
   * After an unlock: an account that is already registered (brought over, or one whose old wizard stopped half way)
   * is recorded as set up, once. Shows nothing.
   */
  void MarkDoneIfRegistered();
  /** "Back" on the name page (not while registering). */
  void OnBack();
  /** "Set up account" on the name page: registers the typed name (one request at a time). */
  void OnRegister();
  /** The wizard will not show again (finished, skipped, or an account was brought over). */
  void MarkCompleted();
  bool IsActive() const { return active_; }

private:
  void LoadIdentityFields();
  void Finish();

  OnboardingPorts ports_;
  OnboardingPage page_;
  bool active_ = false;
  bool busy_ = false;
};

} // namespace pp::dude::present
