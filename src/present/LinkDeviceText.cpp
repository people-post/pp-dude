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
  return {};
}

} // namespace pp::dude::present
