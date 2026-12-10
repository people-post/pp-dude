#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>

namespace pbr {

/**
 * What a background refresh run needs from the app (DEV/PLAN-ios-background-fetch-and-receiving.md A). The app fills
 * them from the platform (foundation/platform/BackgroundRefresh.h), the runtime and InboxArrivals; tests fill them with
 * fakes. Threads as each says.
 */
struct BackgroundRefreshPorts {
  using Clock = std::chrono::steady_clock;

  std::function<Clock::time_point()> now;
  /** Messaging is up (InboxArrivals::MessagingReady). Any thread. */
  std::function<bool()> messaging_ready;
  /** BackgroundSyncScheduler::RequestWakeSync: one forced sync (and the library's 20 s wake window). */
  std::function<void()> request_wake_sync;
  /**
   * The app's background work runs for this long from now (AppLifecycle::OpenWakeWindow; the newest call wins): in
   * the background the coordinator, whose timer wheel carries run_on_ui_after, is paused otherwise.
   */
  std::function<void(std::chrono::milliseconds)> keep_awake;
  /** `fn` on the UI thread after `delay`. */
  std::function<void(std::chrono::milliseconds, std::function<void()>)> run_on_ui_after;
  /** `fn` on the UI thread. Any thread. */
  std::function<void(std::function<void()>)> run_on_ui;
  /** InboxArrivals' listener (called on the UI thread); the id for remove. */
  std::function<uint64_t(std::function<void()>)> add_arrival_listener;
  std::function<void(uint64_t)> remove_arrival_listener;
  /**
   * The platform's end of system task `task` (BackgroundRefresh::Finish); a task already ended or replaced is left
   * alone, so a late end of an older run never ends a newer task. Any thread.
   */
  std::function<void(uint64_t task, bool success)> finish;
  /** This profile has an account (not before registration, not after a reset). UI thread. */
  std::function<bool()> has_account;
  /** Asks the system for the next task, not before `earliest` from now: 0, or the system's error code. UI thread. */
  std::function<long(std::chrono::seconds)> submit;
  /** One developer-log line (no account, peer or message text in it). Any thread. */
  std::function<void(const std::string&)> log_line;
};

/**
 * The end of a system task, once: the run's own end (UI thread) and the system's expiry (any thread) race, and only the
 * first calls `finish`. An atomic compare-and-exchange.
 */
class FinishOnce {
public:
  explicit FinishOnce(std::function<void(bool success)> finish) : finish_(std::move(finish)) {}

  /** True for the one caller that won; it has called `finish(success)`. Any thread. */
  bool TryFinish(bool success);
  bool Finished() const { return done_.load(); }

private:
  std::atomic<bool> done_{false};
  std::function<void(bool)> finish_;
};

/**
 * One system background refresh task, from its begin to its end (PLAN A). Messaging ready at the begin: one forced
 * sync, then the library's whole 20 s window (no early end: nothing says when the inbox is drained). Not ready: wait up
 * to kReadyWait, checking every kTick; ready meanwhile, one forced sync then, and the end at 20 s from the begin; still
 * not ready, the end then. Messaging going down during the run (a logout, a reset) ends it at the next tick, failed.
 * The system's expiry ends it at any time; so does its destruction (a quit), failed. The task's success is "messaging
 * ready at the end". Counts the messages stored meanwhile (InboxArrivals) and logs one begin and one end line.
 *
 * The app's background work is kept running (keep_awake) to the run's last tick plus kAwakeSlack, never shortened at
 * the end: the wake window is newest-wins and cannot be read, so closing it could cut a push's own window opened
 * meanwhile (RequestWakeSync) or a call's end grace. The ticks land on whole seconds from the begin (no drift), so the
 * last one is due well before the window closes.
 *
 * UI thread, except Expire (any thread). Held by a shared pointer (BackgroundRefreshTasks); its timers and its arrival
 * listener hold weak ones.
 */
class BackgroundRefreshRun : public std::enable_shared_from_this<BackgroundRefreshRun> {
public:
  using Clock = BackgroundRefreshPorts::Clock;
  enum class EndReason { Window, NotReady, Expired, Shutdown };

  /** The library's background wake window (core's kBackgroundWakeWindowMs; checked in the .cpp). */
  static constexpr std::chrono::milliseconds kWindow{20000};
  static constexpr std::chrono::milliseconds kReadyWait{8000};
  static constexpr std::chrono::milliseconds kTick{1000};
  /**
   * keep_awake runs this much past the run's last tick: the tick and the window's close are both coordinator timers,
   * and the tick must come first. Small, as the work goes on this long after the task ended.
   */
  static constexpr std::chrono::milliseconds kAwakeSlack{250};

  /**
   * The begin of system task `task` is now (readiness read now too). `on_done(this)`: on the UI thread once the end is
   * through.
   */
  BackgroundRefreshRun(uint64_t task, BackgroundRefreshPorts ports,
                       std::function<void(const BackgroundRefreshRun*)> on_done);
  /** Not ended yet (a quit while it runs): the task ends now, failed, rather than at the system's expiry. */
  ~BackgroundRefreshRun();
  BackgroundRefreshRun(const BackgroundRefreshRun&) = delete;
  BackgroundRefreshRun& operator=(const BackgroundRefreshRun&) = delete;

  /** UI thread. Nothing when already ended (an expiry came first). */
  void Start();
  /** The system's expiry. Any thread. */
  void Expire();
  bool Finished() const { return finish_.Finished(); }
  uint64_t Task() const { return task_; }

private:
  void ScheduleTick();
  void Tick();
  void End(EndReason reason);
  void Cleanup(EndReason reason, bool ready, int64_t ms);

  const uint64_t task_;
  BackgroundRefreshPorts ports_;
  std::function<void(const BackgroundRefreshRun*)> on_done_;
  FinishOnce finish_;
  const Clock::time_point began_;
  const bool ready_at_begin_;
  bool synced_ = false;
  int stored_ = 0;
  uint64_t arrival_listener_ = 0;
};

/**
 * The app's side of the system's refresh tasks: one run at a time, the next request. OnBegin and OnExpired come from
 * the platform on any thread; the run starts on the UI thread. An expiry before the begin reached the UI thread ends the
 * task itself (and nothing starts). The next request, for kNextAfter on (never without an account): after each run
 * always (the system used the last one), and on entering the background only when none of ours is believed pending or
 * the last one went in more than kNextAfter ago — each submit moves the earliest begin out again, so a user who opens
 * the app every few minutes would otherwise postpone it for ever. A failed submit is logged once per code per run of
 * the app (Background App Refresh turned off fails every time).
 */
class BackgroundRefreshTasks : public std::enable_shared_from_this<BackgroundRefreshTasks> {
public:
  using Clock = BackgroundRefreshPorts::Clock;
  static constexpr std::chrono::seconds kNextAfter{15 * 60};

  explicit BackgroundRefreshTasks(BackgroundRefreshPorts ports) : ports_(std::move(ports)) {}

  /** System task `task` began (the platform's id, never 0). Any thread. Needs the object held by a shared pointer. */
  void OnBegin(uint64_t task);
  /** The system wants task `task` ended now. Any thread. */
  void OnExpired(uint64_t task);
  /** The app entered the background. UI thread. */
  void OnEnteredBackground();

private:
  void StartOnUi(uint64_t task);
  void RunDone(const BackgroundRefreshRun* run);
  /** Asks for the next task now (with an account). UI thread. */
  void SubmitNext();

  BackgroundRefreshPorts ports_;
  std::mutex mu_;
  /** A task whose begin is on its way to the UI thread; 0 = none. */
  uint64_t pending_task_ = 0;
  std::shared_ptr<BackgroundRefreshRun> current_;
  /** A request of ours went in and no task has begun since (under mu_: a begin comes on any thread). */
  bool request_pending_ = false;
  /** When the last request went in (UI thread). */
  std::optional<Clock::time_point> last_submit_;
  /** Submit error codes already logged this run of the app (UI thread). */
  std::set<long> logged_submit_codes_;
};

} // namespace pbr
