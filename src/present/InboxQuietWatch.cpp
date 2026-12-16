#include "present/InboxQuietWatch.h"

#include <algorithm>
#include "present/types/Names.h"

namespace pp::dude::present {

void InboxQuietWatch::Start(const Clock::time_point now) {
  started_ = true;
  reason_ = EndReason::None;
  arrivals_ = 0;
  started_at_ = now;
  run_before_ = Clock::duration::zero();
  running_ = true;
  running_since_ = now;
  end_run_ = params_.floor;
}

InboxQuietWatch::Clock::duration InboxQuietWatch::RunElapsed(const Clock::time_point now) const {
  if (!running_) {
    return run_before_;
  }
  return run_before_ + std::max(Clock::duration::zero(), now - running_since_);
}

void InboxQuietWatch::Check(const Clock::time_point now) {
  if (!Active()) {
    return;
  }
  if (now - started_at_ >= params_.cap) {
    reason_ = EndReason::Cap;
    return;
  }
  if (RunElapsed(now) >= end_run_) {
    reason_ = end_run_ > params_.floor ? EndReason::Quiet : EndReason::Floor;
  }
}

void InboxQuietWatch::Arrival(const Clock::time_point now) {
  Check(now);
  if (!Active()) {
    return;
  }
  ++arrivals_;
  end_run_ = std::max(end_run_, RunElapsed(now) + Clock::duration(params_.arrival_quiet));
}

void InboxQuietWatch::Tick(const Clock::time_point now) {
  Check(now);
}

void InboxQuietWatch::Pause(const Clock::time_point now) {
  Check(now);
  if (!Active() || !running_) {
    return;
  }
  run_before_ = RunElapsed(now);
  running_ = false;
}

void InboxQuietWatch::Resume(const Clock::time_point now) {
  Check(now);
  if (!Active() || running_) {
    return;
  }
  running_ = true;
  running_since_ = now;
}

} // namespace pp::dude::present
