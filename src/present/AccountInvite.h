#pragma once

#include "platform/PlatformShare.h"
#include "view/UserFeedback.h"
#include "view/TapAnchor.h"
#include "view/ViewSystem.h"

#include <functional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * What a user sends to a friend (`settings.profile.invite_text`): name and account id in plain words, and the
 * locator a friend pastes into *Add contact* to find them with no directory (ACCOUNT_CARD.md).
 */
inline std::string AccountInviteText(const std::string& nickname, const std::string& account_id,
                                     const std::string& locator) {
  std::string text = ViewText("settings.profile.invite_text",
                              {{"name", nickname.empty() ? account_id : nickname}, {"id", account_id}});
  if (!locator.empty()) {
    text += "\n" + ViewText("settings.profile.invite_locator", {{"locator", locator}});
  }
  return text;
}

/**
 * The same for a friend's account (not the user's own): "{name}'s PP account (account ID {id}). …" and the friend's
 * locator line. `nickname` is the friend's own name, never the remark the user keeps for them.
 */
inline std::string FriendInviteText(const std::string& nickname, const std::string& account_id,
                                    const std::string& locator) {
  std::string text = ViewText("contacts.share.friend_invite_text",
                              {{"name", nickname.empty() ? account_id : nickname}, {"id", account_id}});
  if (!locator.empty()) {
    text += "\n" + ViewText("settings.profile.invite_locator", {{"locator", locator}});
  }
  return text;
}

/** The share sheet points at the tapped button (TapRectOf; the window centre when unknown). */
inline ShareAnchor ShareAnchorOf(const TapRect& rect) {
  return {rect.x, rect.y, rect.w, rect.h};
}

/** System sheet first; where there is none (or it cannot show) copy the invite and say so. */
inline void ShareInviteOrCopy(const std::string& invite,
                              const std::function<bool(const std::string&, ShareAnchor)>& share,
                              const ShareAnchor anchor, const std::function<void(const std::string&)>& copy) {
  if (share && share(invite, anchor)) {
    return;
  }
  if (!copy) {
    return;
  }
  copy(invite);
  UserFeedback::Ok(ViewText("settings.profile.invite_copied"));
}

} // namespace pp::dude::present
