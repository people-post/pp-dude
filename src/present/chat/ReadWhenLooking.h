#pragma once

#include "present/chat/AgentBusyRules.h"

#include <optional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The open chat's transcript is on screen (`chat_shows`), on whichever tab it opened: an AI conversation on Home too
 * (ChatPageShows says no for Home, which is right for its other users). Not while the call's picture fills the window
 * over it: a message that comes in then is not read until the chat is back.
 */
inline bool ChatTranscriptOnScreen(const ShellChromeSnapshot& chrome, const std::string& active_thread,
                                   const std::string& thread_id) {
  return !thread_id.empty() && thread_id == active_thread && chrome.chat_shows;
}

/**
 * A notification tap is waiting to be routed (PendingNotificationTap) to somewhere other than the open chat: a
 * banner tap of another chat, or a message / call alert tap whose chat is not known until it syncs. The app coming
 * to the front for that tap must not read the chat it happens to have open: the route opens the tapped one next.
 */
inline bool TapPendingElsewhere(const std::optional<std::string>& pending_thread, bool pending_route_unknown_thread,
                                const std::string& open_thread) {
  if (pending_thread && !pending_thread->empty()) {
    return *pending_thread != open_thread;
  }
  return pending_route_unknown_thread;
}

/**
 * Whether the open chat is marked read now: the user is looking at the app (AppLifecycle::IsUserAttentive()), a chat
 * is open, its transcript is on screen (ChatTranscriptOnScreen), it has unread messages, and no notification tap is
 * about to open another chat (TapPendingElsewhere). A message that came in while nobody was looking counts as
 * unread even in the open chat; this is what reads it when the person is back.
 */
inline bool ShouldMarkOpenChatRead(bool attentive, bool has_open_chat, bool chat_on_screen, bool has_unread,
                                   bool tap_pending_elsewhere) {
  return attentive && has_open_chat && chat_on_screen && has_unread && !tap_pending_elsewhere;
}

} // namespace pp::dude::present
