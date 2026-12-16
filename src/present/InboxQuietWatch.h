#pragma once

#include <chrono>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * How long to treat the inbox as "still bringing messages in" when nothing says it is done
 * (DEV/PLAN-ios-background-fetch-and-receiving.md 0): the client gets no "this page was the last" signal, so the
 * watch ends on time and on silence. Without arrivals it ends at `floor`; each arrival moves the end to the later of
 * `floor` and `arrival_quiet` after that arrival; it always ends at `cap`. `floor` and `arrival_quiet` count only
 * while the watch runs (Pause / Resume: the caller pauses it while it cannot receive); `cap` counts from Start, paused
 * or not.
 *
 * Pure logic, no clock of its own (the caller passes `now`), no lock: UI thread only.
 */
class InboxQuietWatch {
public:
  using Clock = std::chrono::steady_clock;

  struct Params {
    std::chrono::milliseconds floor;
    std::chrono::milliseconds arrival_quiet;
    std::chrono::milliseconds cap;
  };

  /** Why it ended: Floor (no arrival moved the end past the floor), Quiet (the last arrival's quiet), Cap. */
  enum class EndReason { None, Floor, Quiet, Cap };

  explicit InboxQuietWatch(Params params) : params_(params) {}

  /** Begins (again, from nothing): running, no arrivals. */
  void Start(Clock::time_point now);
  /** One message arrived. Counted only while active. */
  void Arrival(Clock::time_point now);
  /** Ends the watch when its time has come. */
  void Tick(Clock::time_point now);
  /** The floor and the quiet stop counting (the cap does not). No effect when already paused. */
  void Pause(Clock::time_point now);
  /** They count again. No effect when running. */
  void Resume(Clock::time_point now);

  /** Started and not yet ended. */
  bool Active() const { return started_ && reason_ == EndReason::None; }
  bool Done() const { return started_ && reason_ != EndReason::None; }
  EndReason Reason() const { return reason_; }
  /** Arrivals since the last Start while active. */
  int Arrivals() const { return arrivals_; }

private:
  /** Time run (not paused) since Start. */
  Clock::duration RunElapsed(Clock::time_point now) const;
  void Check(Clock::time_point now);

  Params params_;
  bool started_ = false;
  EndReason reason_ = EndReason::None;
  int arrivals_ = 0;
  Clock::time_point started_at_{};
  Clock::duration run_before_{};
  bool running_ = false;
  Clock::time_point running_since_{};
  /** The end, in time run since Start. */
  Clock::duration end_run_{};
};

} // namespace pp::dude::present
