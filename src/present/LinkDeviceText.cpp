#include "present/LinkDeviceText.h"
#include "view/ViewSystem.h"

#include "core/crypto/LinkHandshake.h"
#include "core/error/AppError.h"
#include "present/types/Names.h"

namespace pp::dude::present {

std::string LinkErrorText(const Error& error, const bool on_new_device) {
  if (AppError::IsNewerFormat(error)) {
    return ViewText(on_new_device ? "pin.link_err_newer" : "settings.security.link_device.err_newer");
  }
  if (IsLinkError(error, LinkError::Unreadable)) {
    return ViewText(on_new_device ? "pin.link_err_unreadable" : "settings.security.link_device.err_unreadable");
  }
  if (on_new_device && IsLinkError(error, LinkError::NotForThisDevice)) {
    return ViewText("pin.link_err_not_for_this_device");
  }
  if (on_new_device && IsLinkError(error, LinkError::Expired)) {
    return ViewText("pin.link_err_expired");
  }
  if (on_new_device) {
    return AccountImportErrorText(error);
  }
  return {};
}

std::string AccountImportErrorText(const Error& error) {
  const ErrorCategory category = AppError::CategoryOf(error);
  if (category == ErrorCategory::Auth && error.code == static_cast<int32_t>(Err::Auth::ProfileHoldsOtherAccount)) {
    return ViewText("pin.import_err_other_account");
  }
  if (category == ErrorCategory::Network) {
    return AppError::Display(error);
  }
  return {};
}

} // namespace pp::dude::present
