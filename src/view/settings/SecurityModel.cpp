#include "view/settings/SecurityModel.h"

#include "view/DataEvent.h"

#include <ui/data/DataModelHandle.h>

#include <utility>

namespace pp::dude::view {

SecurityModel::SecurityModel(SecurityActions actions) : actions_(std::move(actions)) {}

void SecurityModel::Bind(ui::DataModelConstructor& ctor, const bool show_change_pin) {
  const auto call = [](const std::function<void()>& action) {
    return DataEvent<>([&action]() {
      if (action) {
        action();
      }
    });
  };
  ctor.BindEventCallback("change_pin", call(actions_.change_pin));
  ctor.BindEventCallback("remove_pin", call(actions_.remove_pin));
  ctor.BindEventCallback("toggle_biometric", call(actions_.toggle_biometric));
  ctor.BindEventCallback("toggle_screen_protection", call(actions_.toggle_screen_protection));
  ctor.BindEventCallback("save_account_copy", call(actions_.save_account_copy));
  ctor.BindEventCallback("clear_undelivered_older_than", call(actions_.clear_undelivered_older_than));
  ctor.BindEventCallback("reset_tool_permissions", call(actions_.reset_tool_permissions));
  ctor.BindEventCallback("reset_profile", call(actions_.reset_profile));
  ctor.BindEventCallback("reset_chats", call(actions_.reset_chats));
  show_change_pin_ = show_change_pin;
  ctor.Bind("show_change_pin", &show_change_pin_);
}

} // namespace pp::dude::view
