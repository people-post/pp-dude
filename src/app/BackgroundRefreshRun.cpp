#include "app/BackgroundRefreshRun.h"

#include "core/runtime/BackgroundSyncScheduler.h"

#include <algorithm>
#include <utility>

namespace pbr {

static_assert(BackgroundRefreshRun::kWindow.count() == static_cast<int64_t>(pp::core::kBackgroundWakeWindowMs),
              "the run lasts the library's background wake window");

namespace {

const char* ReasonWord(const BackgroundRefreshRun::EndReason reason) {
  switch (reason) {
    case BackgroundRefreshRun::EndReason::Window:
      return "window";
    case BackgroundRefreshRun::EndReason::NotReady:
      return "not_ready";
    case BackgroundRefreshRun::EndReason::Expired:
      return "expired";
    case BackgroundRefreshRun::EndReason::Shutdown:
      return "shutdown";
  }
  return "expired";
}

std::string EndLine(const BackgroundRefreshRun::EndReason reason, const int stored, const bool ready_at_begin,
                    const bool ready, const int64_t ms) {
  return std::string("bg-refresh end reason=") + ReasonWord(reason) + " stored=" + std::to_string(stored) +
         " ready_at_begin=" + (ready_at_begin ? "1" : "0") + " ready=" + (ready ? "1" : "0") +
         " ms=" + std::to_string(ms);
}

} // namespace

bool FinishOnce::TryFinish(const bool success) {
  bool expected = false;
  if (!done_.compare_exchange_strong(expected, true)) {
    return false;
  }
  if (finish_) {
    finish_(success);
  }
  return true;
}

BackgroundRefreshRun::BackgroundRefreshRun(const uint64_t task, BackgroundRefreshPorts ports,
                                           std::function<void(const BackgroundRefreshRun*)> on_done)
    : task_(task),
      ports_(std::move(ports)),
      on_done_(std::move(on_done)),
      finish_([finish = ports_.finish, task](const bool success) { finish(task, success); }),
      began_(ports_.now()),
      ready_at_begin_(ports_.messaging_ready()) {}

BackgroundRefreshRun::~BackgroundRefreshRun() {
  if (finish_.TryFinish(false)) {
    if (ports_.log_line) {
      const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(ports_.now() - began_).count();
      ports_.log_line(EndLine(EndReason::Shutdown, stored_, ready_at_begin_, false, ms));
    }
  }
}

void BackgroundRefreshRun::Start() {
  if (Finished()) {
    return; // the system's expiry came first; its cleanup logs the end
  }
  const std::weak_ptr<BackgroundRefreshRun> weak = weak_from_this();
  arrival_listener_ = ports_.add_arrival_listener([weak]() {
    if (auto self = weak.lock()) {
      ++self->stored_;
    }
  });
  ports_.log_line(std::string("bg-refresh begin ready=") + (ready_at_begin_ ? "1" : "0"));
  if (ready_at_begin_) {
    synced_ = true;
    ports_.request_wake_sync();
    ports_.keep_awake(kWindow + kAwakeSlack); // after the sync's own 20 s window: the newer one wins
  } else {
    ports_.keep_awake(kReadyWait + kAwakeSlack);
  }
  ScheduleTick();
}

void BackgroundRefreshRun::ScheduleTick() {
  // To the next whole tick from the begin, not kTick from now: a late tick does not push the rest back.
  const auto elapsed = std::max(Clock::duration::zero(), ports_.now() - began_);
  const auto next = (std::chrono::duration_cast<std::chrono::milliseconds>(elapsed) / kTick + 1) * kTick;
  const auto delay =
      std::max(std::chrono::ceil<std::chrono::milliseconds>(next - elapsed), std::chrono::milliseconds(1));
  const std::weak_ptr<BackgroundRefreshRun> weak = weak_from_this();
  ports_.run_on_ui_after(delay, [weak]() {
    if (auto self = weak.lock()) {
      self->Tick();
    }
  });
}

void BackgroundRefreshRun::Tick() {
  if (Finished()) {
    return; // ended (the expiry): the ticks stop here
  }
  const auto elapsed = ports_.now() - began_;
  if (synced_ && !ports_.messaging_ready()) {
    End(EndReason::NotReady); // messaging went down (a logout, a reset): failed, now
    return;
  }
  if (!synced_ && ports_.messaging_ready()) {
    // Ready late (the vault opened, messaging came up): one forced sync now, the end still 20 s from the begin.
    synced_ = true;
    ports_.request_wake_sync();
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(kWindow - elapsed);
    ports_.keep_awake(std::max(left, std::chrono::milliseconds::zero()) + kAwakeSlack);
  }
  if (synced_ ? elapsed >= kWindow : elapsed >= kReadyWait) {
    End(synced_ ? EndReason::Window : EndReason::NotReady);
    return;
  }
  ScheduleTick();
}

void BackgroundRefreshRun::Expire() {
  End(EndReason::Expired);
}

void BackgroundRefreshRun::End(const EndReason reason) {
  const bool ready = ports_.messaging_ready();
  if (!finish_.TryFinish(ready)) {
    return; // the other end won
  }
  const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(ports_.now() - began_).count();
  // The listener and the count are the UI thread's: the rest of the end goes there (also from the expiry's thread).
  ports_.run_on_ui([self = shared_from_this(), reason, ready, ms]() { self->Cleanup(reason, ready, ms); });
}

void BackgroundRefreshRun::Cleanup(const EndReason reason, const bool ready, const int64_t ms) {
  if (arrival_listener_ != 0) {
    ports_.remove_arrival_listener(arrival_listener_);
    arrival_listener_ = 0;
  }
  ports_.log_line(EndLine(reason, stored_, ready_at_begin_, ready, ms));
  if (on_done_) {
    on_done_(this);
  }
}

void BackgroundRefreshTasks::OnBegin(const uint64_t task) {
  {
    std::lock_guard lock(mu_);
    pending_task_ = task;
    request_pending_ = false; // the system used our request
  }
  ports_.run_on_ui([weak = weak_from_this(), task]() {
    if (auto self = weak.lock()) {
      self->StartOnUi(task);
    }
  });
}

void BackgroundRefreshTasks::StartOnUi(const uint64_t task) {
  std::shared_ptr<BackgroundRefreshRun> run;
  std::shared_ptr<BackgroundRefreshRun> previous;
  {
    std::lock_guard lock(mu_);
    if (pending_task_ != task) {
      return; // an expiry already ended this task (or a newer one began): no run, so nothing to end again
    }
    pending_task_ = 0;
    // Made and published under the lock (its constructor only reads the clock and the ready flag), so an expiry is
    // either still "pending" above or finds this run.
    run = std::make_shared<BackgroundRefreshRun>(task, ports_,
                                                 [weak = weak_from_this()](const BackgroundRefreshRun* done) {
                                                   if (auto self = weak.lock()) {
                                                     self->RunDone(done);
                                                   }
                                                 });
    previous = std::exchange(current_, run);
  }
  if (previous) {
    previous->Expire(); // one task at a time: an unfinished earlier run ends now (its task, not this one)
  }
  run->Start();
}

void BackgroundRefreshTasks::OnExpired(const uint64_t task) {
  std::shared_ptr<BackgroundRefreshRun> run;
  bool pending = false;
  {
    std::lock_guard lock(mu_);
    run = current_;
    if (pending_task_ == task) {
      pending_task_ = 0;
      pending = true;
    }
  }
  if (!pending) {
    if (run && run->Task() == task) {
      run->Expire();
    }
    return;
  }
  // The begin has not reached the UI thread: end the system's task here; the posted start then finds nothing to do.
  const bool ready = ports_.messaging_ready();
  ports_.finish(task, ready);
  ports_.log_line(EndLine(BackgroundRefreshRun::EndReason::Expired, 0, false, ready, 0));
  ports_.run_on_ui([weak = weak_from_this()]() {
    if (auto self = weak.lock()) {
      self->SubmitNext();
    }
  });
}

void BackgroundRefreshTasks::RunDone(const BackgroundRefreshRun* run) {
  {
    std::lock_guard lock(mu_);
    if (current_.get() == run) {
      current_.reset();
    }
  }
  SubmitNext();
}

void BackgroundRefreshTasks::OnEnteredBackground() {
  bool pending = false;
  {
    std::lock_guard lock(mu_);
    pending = request_pending_;
  }
  if (pending && last_submit_ && ports_.now() - *last_submit_ < kNextAfter) {
    return; // ours is waiting: asking again would only move its earliest begin out
  }
  SubmitNext();
}

void BackgroundRefreshTasks::SubmitNext() {
  if (!ports_.has_account()) {
    return;
  }
  const long code = ports_.submit(kNextAfter);
  if (code == 0) {
    last_submit_ = ports_.now();
    std::lock_guard lock(mu_);
    request_pending_ = true;
    return;
  }
  if (logged_submit_codes_.insert(code).second) {
    ports_.log_line("bg-refresh submit failed code=" + std::to_string(code));
  }
}

} // namespace pbr
