#pragma once

#include <functional>
#include <string>
#include "view/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::view {

/** What the "New account / I already have an account" card lets the user do; its owner implements it. */
struct AccountActions {
  std::function<void()> new_account;
  std::function<void()> have_account;
  /** "Retry" on "the device's storage is not ready". */
  std::function<void()> retry;
  /** The card's close button or the scrim. */
  std::function<void()> close;
};

/**
 * The "account" data model the pages share (DEV/DESIGN-register-later.md § 1): which view a page shows for the account
 * ("", "card", "loading", "failed"), the busy state, and the card as a sheet over the app. Its owner decides; this
 * shows it. UI thread.
 */
class AccountModel {
public:
  explicit AccountModel(AccountActions actions);

  /** Puts the sheet's markup over the app; an empty body clears it. */
  void BindMount(std::function<void(const std::string& body)> mount_sheet);
  bool RegisterModel(ui::Context* context);

  std::string page_view() const { return page_view_; }
  /** The pages' view key (nothing changes when it is the same). */
  void SetPageView(const std::string& key);
  bool busy() const { return busy_; }
  void SetBusy(bool busy);
  bool sheet_shown() const { return sheet_shown_; }
  /** Mounts or clears the card's sheet (nothing changes when it is so already). */
  void ShowSheet(bool shown);

private:
  AccountActions actions_;
  std::function<void(const std::string& body)> mount_sheet_;
  std::string page_view_ = "loading";
  bool busy_ = false;
  bool sheet_shown_ = false;
};

} // namespace pp::dude::view
