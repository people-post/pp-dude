#pragma once

#include "calls/CallSessionQueries.h"
#include "view/shell/CallChromeActions.h"

#include <functional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Call action ports for chat / shell / people-picker: the call chrome's own (view::CallChromeActions, what the shell
 * runs) and the screens'. Application fills them from its CallController. Clear via BindCallActions({}).
 */
struct CallActionsPorts : CallChromeActions {
  // Chat
  /**
   * A chat calls — its call button, a tapped call record (#164), a group's Join: CallPresenter::CallFromChat (a call
   * that goes on is joined, video this device cannot send goes voice). False when nothing was asked.
   */
  std::function<bool(const std::string& thread_id, bool want_video)> start_call;
  std::function<void()> refresh_pending_ring;
  /**
   * This device can place a call to a person now: messaging and the mesh are ready (the chat header's call button
   * shows on the same condition). The contact page and list rows read it too.
   */
  std::function<bool()> peer_calls_ready;
  /** Platform can encode/send video for a call (gates the "Video call" menu item). */
  std::function<bool()> video_call_available;
  /** A group call goes on in this chat that this device may join (the call button reads "Join"). */
  std::function<bool(const std::string& thread_id)> call_joinable;
  /** Phones: the bar under a group chat's header while its call may be joined ("" = no bar). */
  std::function<std::string(const std::string& thread_id)> call_join_bar_text;
  /**
   * Phone Home's Calls widget: called on the UI thread, it returns a read of this profile's newest calls (at most
   * `limit`) that is safe to run on a worker (it opens its own store handle); empty while there is no profile.
   */
  std::function<std::function<std::vector<call_queries::RecentCall>()>(size_t limit)> recent_calls_reader;

  // PeoplePicker
  std::function<void(const std::vector<std::string>& identities)> invite_identities;
  /** V062 2: the add-people picker lists `identity` for the active call (a group's call: per the guest rule). */
  std::function<bool(const std::string& identity)> may_add_to_call;
  std::function<bool(const std::string& thread_id, bool video_allowed, const std::vector<std::string>& identities)>
      start_with_invitees;
};

} // namespace pp::dude::present
