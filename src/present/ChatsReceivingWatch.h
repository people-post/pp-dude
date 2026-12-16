#pragma once

#include "present/InboxQuietWatch.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * When the Chats list says "Receiving messages…" (DEV/PLAN-ios-background-fetch-and-receiving.md B). It starts on a
 * return to the foreground after more than kAwayBeforeReceiving away, and at the app's first messaging-ready seen in
 * the foreground (a cold start counts as a long time away; with a custom PIN that is after the unlock). A start is
 * taken only in the foreground: messaging that came up in the background (a launch by the system's background refresh
 * or a push) leaves it due for the next return to the foreground, whatever the time away — the first time the user
 * sees the app in this process. A start that finds messaging down waits for the next messaging-ready. Never on a
 * reconnect. It lasts as InboxQuietWatch says with kParams; the floor and the quiet count only while the link is online
 * (paused otherwise), the cap from the start.
 *
 * Two clocks, both passed in: `now` (steady, the app's UI clock) for the floor, the quiet and the cap, which run in the
 * foreground only; `away_ms` for the time away alone, from a clock that keeps counting while the device sleeps
 * (util::MonotonicNowMs: CLOCK_MONOTONIC on Apple, CLOCK_BOOTTIME on Android) — Apple's steady_clock stops while the
 * phone sleeps, so a phone an hour in a pocket would read a few minutes away. A negative time away (a clock that went
 * back) counts as long enough.
 *
 * Receiving() is what the app gives ShellHost::SetChatsReceiving, which shows it only on the online line; Shown() is
 * the same decision, for tests. Pure, UI thread only.
 */
class ChatsReceivingWatch {
public:
  using Clock = InboxQuietWatch::Clock;

  static constexpr std::chrono::minutes kAwayBeforeReceiving{5};
  /** Six seconds online at least (three of the foreground's 2 s polls), 4 s after the last arrival, 60 s at most. */
  static constexpr InboxQuietWatch::Params kParams{std::chrono::milliseconds(6000), std::chrono::milliseconds(4000),
                                                   std::chrono::milliseconds(60000)};

  ChatsReceivingWatch() : watch_(kParams) {}

  /** The app went to the background proper (a phone's; desktops do not send it). `away_ms`: the away clock now. */
  void EnteredBackground(int64_t away_ms);
  /**
   * The app is (back) in the foreground: will-enter and did-enter both call it (a repeat changes nothing); also the
   * first return of a process the system launched in the background, which never entered the background.
   */
  void Foreground(Clock::time_point now, int64_t away_ms);
  /** Messaging is ready; `shown`: the app is in the foreground now (os::AppShownNow). */
  void MessagingReady(Clock::time_point now, bool shown);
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
  /** A start is due: the app's start, or a return after a long time away; taken in the foreground at messaging-ready. */
  bool start_due_ = true;
  bool messaging_ready_ = false;
  bool foreground_ = false;
  bool online_ = false;
  /** The away clock when the app entered the background; none while in the foreground. */
  std::optional<int64_t> background_since_ms_;
};

} // namespace pp::dude::present
