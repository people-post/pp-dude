#include "feature/presenters/ChatsReceivingWatch.h"

namespace pbr {

void ChatsReceivingWatch::EnteredBackground(const Clock::time_point now) {
  background_since_ = now;
}

void ChatsReceivingWatch::WillEnterForeground(const Clock::time_point now) {
  if (background_since_ && now - *background_since_ > kAwayBeforeReceiving) {
    start_due_ = true;
  }
  background_since_.reset();
  TryStart(now);
}

void ChatsReceivingWatch::MessagingReady(const Clock::time_point now) {
  messaging_ready_ = true;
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
  if (!start_due_ || !messaging_ready_) {
    return;
  }
  start_due_ = false;
  watch_.Start(now);
  if (!online_) {
    watch_.Pause(now);
  }
}

} // namespace pbr
