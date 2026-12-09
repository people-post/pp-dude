#pragma once

#include "feature/presenters/InboxQuietWatch.h"

#include <chrono>
#include <optional>

namespace pbr {

/**
 * When the Chats list says "Receiving messages…" (DEV/PLAN-ios-background-fetch-and-receiving.md B). It starts on a
 * return to the foreground after more than kAwayBeforeReceiving away, and at the app's first messaging-ready (a cold
 * start counts as a long time away; with a custom PIN that is after the unlock); a start that finds messaging down
 * waits for the next messaging-ready. Never on a reconnect. It lasts as InboxQuietWatch says with kParams; the floor
 * and the quiet count only while the link is online (paused otherwise), the cap from the start.
 *
 * Receiving() is what the app gives ShellHost::SetChatsReceiving, which shows it only on the online line; Shown() is
 * the same decision, for tests. Pure, clock passed in, UI thread only.
 */
class ChatsReceivingWatch {
public:
  using Clock = InboxQuietWatch::Clock;

  static constexpr std::chrono::minutes kAwayBeforeReceiving{5};
  /** Six seconds online at least (three of the foreground's 2 s polls), 4 s after the last arrival, 60 s at most. */
  static constexpr InboxQuietWatch::Params kParams{std::chrono::milliseconds(6000), std::chrono::milliseconds(4000),
                                                   std::chrono::milliseconds(60000)};

  ChatsReceivingWatch() : watch_(kParams) {}

  /** The app went to the background proper (a phone's; desktops do not send it). */
  void EnteredBackground(Clock::time_point now);
  /** The app is coming back from the background proper. */
  void WillEnterForeground(Clock::time_point now);
  void MessagingReady(Clock::time_point now);
  /** Messaging stopped (a reset, a quit): the line goes; a start still due waits for the next messaging-ready. */
  void MessagingStopped();
  /** The status line's link: online or not (connecting, offline, unknown). */
  void LinkOnline(Clock::time_point now, bool online);
  /** A received message was stored (InboxArrivals). */
  void Arrival(Clock::time_point now);
  void Tick(Clock::time_point now);

  bool Receiving() const { return watch_.Active(); }
  bool Shown() const { return Receiving() && online_; }

private:
  void TryStart(Clock::time_point now);

  InboxQuietWatch watch_;
  /** A start is due: the app's start, or a return after a long time away; taken at messaging-ready. */
  bool start_due_ = true;
  bool messaging_ready_ = false;
  bool online_ = false;
  std::optional<Clock::time_point> background_since_;
};

} // namespace pbr
