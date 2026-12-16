#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <utility>
#include <vector>
#include "platform/types/Names.h"

namespace pp::dude::platform {

/**
 * "A received message was stored": the point the app's watchers of the inbox listen at — the background refresh
 * (BackgroundRefreshRun) counts what it brought in, the Chats list's "Receiving messages…" line
 * (ChatsReceivingWatch) stays up while messages keep coming. ChatController's one handler of the hub's
 * SetOnInboundMessage feeds it (DEV/PLAN-ios-background-fetch-and-receiving.md 0), after its own work (a notification
 * tap's route); the library gives that handler one slot only. Also holds whether messaging is ready (the app sets it
 * at messaging-ready and clears it when messaging stops), for the watchers to ask.
 *
 * Threads: NoteArrival is called on the UI thread and calls the listeners there. AddListener / RemoveListener may be
 * called on any thread (one lock). A dispatch copies the listeners under the lock and calls them outside it, checking
 * before each call that its id is still listed: a listener may remove itself (or another) inside its call, and a
 * removed one is not called again. A removal from another thread while a dispatch is under way may still see that one
 * call through (the check and the call are not one step): such a listener holds weak references. MessagingReady /
 * SetMessagingReady: any thread.
 */
class InboxArrivals {
public:
  using ListenerId = uint64_t;

  /** The app's one instance. Tests make their own. */
  static InboxArrivals& Instance();

  InboxArrivals() = default;
  InboxArrivals(const InboxArrivals&) = delete;
  InboxArrivals& operator=(const InboxArrivals&) = delete;

  /** Never returns 0 (RemoveListener(0) does nothing). */
  ListenerId AddListener(std::function<void()> listener);
  void RemoveListener(ListenerId id);

  /** One received message was stored. UI thread. */
  void NoteArrival();

  void SetMessagingReady(bool ready) { messaging_ready_.store(ready); }
  bool MessagingReady() const { return messaging_ready_.load(); }

private:
  bool Listed(ListenerId id) const;

  mutable std::mutex mu_;
  std::vector<std::pair<ListenerId, std::function<void()>>> listeners_;
  ListenerId next_id_ = 1;
  std::atomic<bool> messaging_ready_{false};
};

} // namespace pp::dude::platform
