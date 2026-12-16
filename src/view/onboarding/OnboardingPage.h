#pragma once

#include "view/onboarding/OnboardingRules.h"

#include <ui/base/Types.h>

#include <functional>
#include <string>
#include "view/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::view {

/** What the new-account page lets the user do; the page's owner implements it. */
struct OnboardingActions {
  /** "Set up account" with the name in the field (nickname()). */
  std::function<void()> register_name;
  /** "Back". */
  std::function<void()> back;
};

/**
 * The new-account page's view (DEV/DESIGN-register-later.md § 3): the "onboarding" data model, the name field and its
 * markup in the shell overlay. It shows what its owner sets and reports taps through OnboardingActions.
 */
class OnboardingPage {
public:
  explicit OnboardingPage(OnboardingActions actions);

  /** Puts the page's markup into the shell overlay; an empty body clears it. */
  void BindMount(std::function<void(const std::string& body)> mount);
  bool RegisterModel(ui::Context* context);

  /** Mounts the page at `step`. */
  void Show(OnboardingStep step);
  /** Takes the page out of the overlay. */
  void Hide();

  /** The text in the name field. */
  std::string nickname() const { return nickname_.c_str(); }
  void SetNickname(const std::string& nickname);
  /** The line under the field ("" clears it). */
  void ShowError(const std::string& text);
  /** A registration is under way: the buttons are off. */
  void SetBusy(bool busy);

private:
  void Dirty(const char* key);
  void DirtyAll();

  OnboardingActions actions_;
  std::function<void(const std::string& body)> mount_;
  ui::String step_key_;
  ui::String nickname_;
  ui::String error_;
  bool busy_ = false;
  bool name_blank_ = true; // the Register button is off while the typed name is blank
};

} // namespace pp::dude::view
