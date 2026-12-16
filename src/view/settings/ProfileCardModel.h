#pragma once

#include "view/TapAnchor.h"

#include <functional>
#include <string>
#include "view/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::view {

/** What Me → Profile's card lets the user do; its owner implements it. */
struct ProfileCardActions {
  /** The "QR code" button: the full-page "My QR code". */
  std::function<void()> show_my_qr;
  /** "Set up account" / "Renew". */
  std::function<void()> register_profile;
  std::function<void()> rotate_brief_llm_key;
  std::function<void()> copy_id;
  /** A tap on the photo; the menu (if any) opens at `at`. */
  std::function<void(MenuAnchor at)> tap_avatar;
  /** "Change photo"; the menu opens at `at`. */
  std::function<void(MenuAnchor at)> pick_icon;
  std::function<void()> clear_icon;
  /** "Share"; the sheet points at `from`. */
  std::function<void(TapRect from)> share;
};

/**
 * Me → Profile's card as the settings model shows it: the invite's QR code (shown or folded) and the "Updating…"
 * state of the update button. Its owner fills it. UI thread.
 */
class ProfileCardModel {
public:
  explicit ProfileCardModel(ProfileCardActions actions);

  /** Its fields and events in the settings model. */
  void Bind(ui::DataModelConstructor& ctor);
  /** The invite locator the card shows: its QR code is made again only when it changes. */
  void ShowInvite(const std::string& locator);
  bool registering() const { return registering_; }
  /** The update button reads "Updating…" and is greyed. */
  void SetRegistering(bool registering);

private:
  ProfileCardActions actions_;
  std::string qr_locator_;
  std::string qr_svg_rml_;
  bool show_qr_ = false;
  bool registering_ = false;
};

} // namespace pp::dude::view
