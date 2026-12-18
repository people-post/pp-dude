#pragma once

#include <functional>
#include "view/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::view {

/** Me → Security and Storage's buttons; their owner implements them (each asks first). */
struct SecurityActions {
  std::function<void()> change_pin;
  std::function<void()> remove_pin;
  std::function<void()> toggle_biometric;
  std::function<void()> toggle_screen_protection;
  std::function<void()> save_account_copy;
  std::function<void()> clear_undelivered_older_than;
  std::function<void()> reset_tool_permissions;
  std::function<void()> reset_profile;
  std::function<void()> reset_chats;
};

/** Me → Security and Storage's buttons in the settings model, and whether "Change PIN" shows. UI thread. */
class SecurityModel {
public:
  explicit SecurityModel(SecurityActions actions);

  /** Its fields and events in the settings model; "Change PIN" shows with `show_change_pin`. */
  void Bind(ui::DataModelConstructor& ctor, bool show_change_pin);

private:
  SecurityActions actions_;
  bool show_change_pin_ = true;
};

} // namespace pp::dude::view
