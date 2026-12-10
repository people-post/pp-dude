#pragma once

#include "gui/onboarding/OnboardingPorts.h"
#include "gui/onboarding/OnboardingRules.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Event.h>
#include <ui/base/Types.h>

#include <string>

namespace pbr {

/**
 * The new-account page (DEV/DESIGN-register-later.md § 3): the name, then the registration; "Back" leaves it with no
 * account. Opened by the account card's "New account" (Start), never by itself. Presentation only; everything it does
 * goes through OnboardingPorts.
 */
class OnboardingController {
public:
  OnboardingController() = default;
  static OnboardingController& Instance();
  static void InstallInstance(OnboardingController& controller);
  static void ClearInstance();

  void BindPorts(OnboardingPorts ports);
  bool RegisterModel(ui::Context* context);

  /**
   * "New account": the name page, for an identity that is ready and not registered (OnboardingStartStep); false
   * (nothing shown) otherwise — a registered identity never gets it.
   */
  bool Start();
  /**
   * After an unlock: an account that is already registered (brought over, or one whose old wizard stopped half way)
   * is recorded as set up, once, so what waits for that (LAN discovery) runs. Shows nothing.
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
  static void NameChangedCallback(ui::DataModelHandle model, ui::Event& ev, const ui::VariantList& args);
  static void RegisterCallback(ui::DataModelHandle model, ui::Event& ev, const ui::VariantList& args);
  static void BackCallback(ui::DataModelHandle model, ui::Event& ev, const ui::VariantList& args);

  void ShowStep(OnboardingStep step);
  void LoadIdentityFields();
  void Finish();
  void Mount();
  void DirtyAll();

  OnboardingPorts ports_;
  bool active_ = false;
  OnboardingStep step_ = OnboardingStep::None;
  ui::String step_key_;
  ui::String nickname_;
  ui::String error_;
  bool busy_ = false;
  bool name_blank_ = true; // the Register button is off while the typed name is blank
};

} // namespace pbr
