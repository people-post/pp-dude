#include "present/ChatsReceivingWatch.h"
#include "present/types/Names.h"

namespace pp::dude::present {

void ChatsReceivingWatch::EnteredBackground(const int64_t away_ms) {
  foreground_ = false;
  background_since_ms_ = away_ms;
}

void ChatsReceivingWatch::Foreground(const Clock::time_point now, const int64_t away_ms) {
  if (background_since_ms_) {
    const int64_t away = away_ms - *background_since_ms_;
    const int64_t long_enough = std::chrono::duration_cast<std::chrono::milliseconds>(kAwayBeforeReceiving).count();
    if (away < 0 || away > long_enough) {
      start_due_ = true;
    }
    background_since_ms_.reset();
  }
  foreground_ = true;
  TryStart(now);
}

void ChatsReceivingWatch::MessagingReady(const Clock::time_point now, const bool shown) {
  messaging_ready_ = true;
  foreground_ = shown;
  TryStart(now);
}

void ChatsReceivingWatch::MessagingStopped() {
  messaging_ready_ = false;
  watch_ = InboxQuietWatch(kParams);
}

void ChatsReceivingWatch::LinkOnline(const Clock::time_point now, const bool online) {
  online_ = online;
  if (online) {
    watch_.Resume(now);
  } else {
    watch_.Pause(now);
  }
}

void ChatsReceivingWatch::Arrival(const Clock::time_point now) {
  watch_.Arrival(now);
}

void ChatsReceivingWatch::Tick(const Clock::time_point now) {
  watch_.Tick(now);
}

void ChatsReceivingWatch::TryStart(const Clock::time_point now) {
  if (!start_due_ || !messaging_ready_ || !foreground_) {
    return;
  }
  start_due_ = false;
  watch_.Start(now);
  if (!online_) {
    watch_.Pause(now);
  }
}

} // namespace pp::dude::present
