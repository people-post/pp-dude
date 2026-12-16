#pragma once

#include "platform/InboxArrivals.h"
#include "platform/PendingNotificationTap.h"

#include <functional>
#include <string>
#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * ChatController's handler of the hub's one SetOnInboundMessage slot (a received message was stored; UI thread): a
 * message or call alert's tap that waited for this message opens its chat, then the arrival goes to the app's inbox
 * watchers (InboxArrivals: the background refresh's count, the Chats list's "Receiving messages…" line).
 */
inline void RouteInboundMessage(const std::string& message_id, std::string thread_id, PendingNotificationTap& taps,
                                const PendingNotificationTap::Clock::time_point now, InboxArrivals& arrivals,
                                const std::function<void(std::string)>& open_thread) {
  if (taps.TakeHintedRoute(message_id, now)) {
    open_thread(std::move(thread_id));
  }
  arrivals.NoteArrival();
}

} // namespace pp::dude::present
