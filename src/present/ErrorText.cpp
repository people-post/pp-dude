#include "present/ErrorText.h"

#include "core/error/AppError.h"
#include "view/UserFeedback.h"
#include "view/ViewSystem.h"
#include "present/types/Names.h"

namespace pp::dude::present {

std::string UserErrorText(const Error& err) {
  return AppError::Display(err);
}

std::string UserErrorText(const Error& err, const bool device_offline) {
  if (device_offline && AppError::CategoryOf(err) == ErrorCategory::Network &&
      err.code != static_cast<int32_t>(Err::Network::HttpError) &&
      err.code != static_cast<int32_t>(Err::Network::HttpRejected) &&
      err.code != static_cast<int32_t>(Err::Network::RecipientNotRegistered) &&
      err.code != static_cast<int32_t>(Err::Network::PaymentRequired)) {
    return ViewText("errors.network.offline");
  }
  return UserErrorText(err);
}

std::string AttachmentFailureText(const Error& err, const bool device_offline, const bool offline_stop) {
  if (offline_stop) {
    return ViewText("errors.network.offline");
  }
  return UserErrorText(err, device_offline);
}

std::string FailWithError(const Error& err) {
  const std::string display = UserErrorText(err);
  UserFeedback::Fail(display);
  return display;
}

} // namespace pp::dude::present
