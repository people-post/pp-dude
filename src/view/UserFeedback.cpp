#include "view/UserFeedback.h"

#include "view/shell/ShellFeedback.h"
#include "view/types/Names.h"

namespace pp::dude::view {

ShellFeedbackPorts UserFeedback::ports_;

void UserFeedback::BindPorts(ShellFeedbackPorts ports) {
  ports_ = std::move(ports);
}

void UserFeedback::Ok(const std::string& message) {
  if (ports_.show_toast) {
    ports_.show_toast(message, ToastDuration::Short);
  }
}

void UserFeedback::Note(const std::string& message) {
  if (ports_.show_toast) {
    ports_.show_toast(message, ToastDuration::Long);
  }
}

void UserFeedback::DismissToast() {
  if (ports_.dismiss_toast) {
    ports_.dismiss_toast();
  }
}

void UserFeedback::DismissToastWithMessage(const std::string& message) {
  if (ports_.dismiss_toast_with_message) {
    ports_.dismiss_toast_with_message(message);
  }
}

void UserFeedback::Fail(const std::string& message) {
  if (ports_.show_toast) {
    ports_.show_toast(message, ToastDuration::Long);
  }
}

void UserFeedback::NeedsSetup(const std::string& message, const bool sticky) {
  if (ports_.show_banner) {
    ports_.show_banner(message, sticky);
  }
}

void UserFeedback::Alert(const std::string& title, const std::string& message, std::function<void()> on_ok,
                         const std::string& ok_label) {
  if (ports_.show_alert) {
    ports_.show_alert(title, message, std::move(on_ok), ok_label);
  }
}

void UserFeedback::Confirm(const std::string& title, const std::string& message, std::function<void(bool)> on_result,
                           const std::string& ok_label) {
  if (ports_.show_confirm) {
    ports_.show_confirm(title, message, std::move(on_result), ok_label);
  }
}

void UserFeedback::ConfirmDestructive(const std::string& title, const std::string& message,
                                      std::function<void(bool)> on_result, const std::string& ok_label) {
  if (ports_.show_confirm_destructive) {
    ports_.show_confirm_destructive(title, message, std::move(on_result), ok_label);
  } else if (ports_.show_confirm) {
    ports_.show_confirm(title, message, std::move(on_result), ok_label);
  }
}

} // namespace pp::dude::view
