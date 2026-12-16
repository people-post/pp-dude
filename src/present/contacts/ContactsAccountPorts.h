#pragma once

#include "platform/PlatformShareImage.h"
#include "core/people/ProfileIdentityView.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/** This device's own account, for the phone Add contact sheet's "my account" card, QR code and invite. */
struct ContactsAccountPorts {
  std::function<ProfileIdentityView()> load_identity;
  /** This account's `.ppcard` (the file form, with the account card). Empty where the page does not share a file. */
  std::function<Roe<std::string>()> own_card_file;
  /** The QR page's "Share" button: the system sheet for a picture (PNG from memory); empty where there is none. */
  std::function<bool(const std::vector<uint8_t>& png, ShareAnchor anchor)> share_image;
  /** The QR page's second button: what saving does here (nothing: the button is hidden) and how. */
  ImageSaveKind save_image_kind = ImageSaveKind::None;
  std::function<void(const std::string& suggested_name, std::vector<uint8_t> png,
                     std::function<void(ImageSaveResult)> done)>
      save_image;
};

} // namespace pp::dude::present
