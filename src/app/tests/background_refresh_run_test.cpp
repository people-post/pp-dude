#include "app/BackgroundRefreshRun.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace pbr {
namespace {

using namespace std::chrono_literals;
using Clock = BackgroundRefreshPorts::Clock;
constexpr uint64_t kTask = 7;

/** The app around a run: a fake clock, timers that fire as the clock moves, a UI queue, the platform's calls counted. */
class FakeApp {
public:
  FakeApp() = default;
  FakeApp(const FakeApp&) = delete;
  FakeApp& operator=(const FakeApp&) = delete;

  BackgroundRefreshPorts Ports() {
    BackgroundRefreshPorts ports;
    ports.now = [this]() { return now; };
    ports.messaging_ready = [this]() { return ready.load(); };
    ports.request_wake_sync = [this]() { ++wake_syncs; };
    ports.keep_awake = [this](const std::chrono::milliseconds window) {
      awake.push_back(window);
      awake_until.push_back(now + window);
    };
    ports.run_on_ui_after = [this](const std::chrono::milliseconds delay, std::function<void()> fn) {
      timers.push_back({now + delay, std::move(fn)});
    };
    ports.run_on_ui = [this](std::function<void()> fn) { ui.push_back(std::move(fn)); };
    ports.add_arrival_listener = [this](std::function<void()> fn) {
      const uint64_t id = next_listener++;
      listeners[id] = std::move(fn);
      return id;
    };
    ports.remove_arrival_listener = [this](const uint64_t id) { listeners.erase(id); };
    ports.finish = [this](const uint64_t task, const bool success) {
      finished_tasks.push_back(task);
      finishes.push_back(success);
    };
    ports.has_account = [this]() { return account; };
    ports.submit = [this](const std::chrono::seconds earliest) {
      submits.push_back(earliest);
      return submit_code;
    };
    ports.log_line = [this](const std::string& line) { logs.push_back(line); };
    return ports;
  }

  void Pump() {
    while (!ui.empty()) {
      auto queued = std::move(ui);
      ui.clear();
      for (auto& fn : queued) {
        fn();
      }
    }
  }

  /** Moves the clock to `to`, firing the timers due on the way, in order (each on the UI thread). */
  void AdvanceTo(const Clock::time_point to) {
    for (;;) {
      auto next =
          std::min_element(timers.begin(), timers.end(), [](const Timer& a, const Timer& b) { return a.due < b.due; });
      if (next == timers.end() || next->due > to) {
        break;
      }
      now = next->due;
      std::function<void()> fn = std::move(next->fn);
      timers.erase(next);
      fn();
      Pump();
    }
    now = to;
    Pump();
  }

  void Arrive() {
    auto copy = listeners;
    for (auto& [id, fn] : copy) {
      fn();
    }
  }

  std::string EndLine() const {
    for (const std::string& line : logs) {
      if (line.rfind("bg-refresh end ", 0) == 0) {
        return line;
      }
    }
    return {};
  }

  struct Timer {
    Clock::time_point due;
    std::function<void()> fn;
  };

  const Clock::time_point t0{std::chrono::hours(1)};
  Clock::time_point now = t0;
  std::atomic<bool> ready{false};
  bool account = true;
  long submit_code = 0;
  int wake_syncs = 0;
  std::vector<std::chrono::milliseconds> awake;
  std::vector<Clock::time_point> awake_until;
  std::vector<Timer> timers;
  std::vector<std::function<void()>> ui;
  std::map<uint64_t, std::function<void()>> listeners;
  uint64_t next_listener = 1;
  std::vector<bool> finishes;
  std::vector<uint64_t> finished_tasks;
  std::vector<std::chrono::seconds> submits;
  std::vector<std::string> logs;
};

std::shared_ptr<BackgroundRefreshTasks> BeginTask(FakeApp& app) {
  auto tasks = std::make_shared<BackgroundRefreshTasks>(app.Ports());
  tasks->OnBegin(kTask);
  app.Pump();
  return tasks;
}

TEST(BackgroundRefreshRunTest, ReadyItSyncsOnceAndRunsTheWholeWindow) {
  FakeApp app;
  app.ready = true;
  auto tasks = BeginTask(app);
  EXPECT_EQ(app.logs.front(), "bg-refresh begin ready=1");
  EXPECT_EQ(app.wake_syncs, 1);
  ASSERT_FALSE(app.awake_until.empty());
  EXPECT_GE(app.awake_until.back(), app.t0 + 20s) << "the work runs (coordinator timers too) past the window";

  app.AdvanceTo(app.t0 + 19s);
  EXPECT_TRUE(app.finishes.empty()) << "no early end on silence";
  app.AdvanceTo(app.t0 + 20s);
  EXPECT_EQ(app.finishes, (std::vector<bool>{true}));
  EXPECT_EQ(app.wake_syncs, 1);
  EXPECT_EQ(app.EndLine(), "bg-refresh end reason=window stored=0 ready_at_begin=1 ready=1 ms=20000");
  EXPECT_EQ(app.submits, (std::vector<std::chrono::seconds>{15min})) << "the next one is asked for";
  EXPECT_TRUE(app.listeners.empty()) << "the arrival listener is gone";

  app.AdvanceTo(app.t0 + 60s);
  EXPECT_EQ(app.finishes.size(), 1u) << "the timers stop with it";
}

TEST(BackgroundRefreshRunTest, NotReadyWithinEightSecondsItEndsAndFails) {
  FakeApp app;
  auto tasks = BeginTask(app);
  EXPECT_EQ(app.logs.front(), "bg-refresh begin ready=0");
  ASSERT_FALSE(app.awake_until.empty());
  EXPECT_GE(app.awake_until.back(), app.t0 + 8s);
  app.AdvanceTo(app.t0 + 7s);
  EXPECT_TRUE(app.finishes.empty());
  app.AdvanceTo(app.t0 + 8s);
  EXPECT_EQ(app.finishes, (std::vector<bool>{false}));
  EXPECT_EQ(app.wake_syncs, 0) << "nothing to sync with: messaging is not up";
  EXPECT_EQ(app.EndLine(), "bg-refresh end reason=not_ready stored=0 ready_at_begin=0 ready=0 ms=8000");
}

TEST(BackgroundRefreshRunTest, ReadyAtThreeSecondsItSyncsThenAndEndsAtTwenty) {
  FakeApp app;
  auto tasks = BeginTask(app);
  app.AdvanceTo(app.t0 + 2500ms);
  app.ready = true;
  app.AdvanceTo(app.t0 + 3s);
  EXPECT_EQ(app.wake_syncs, 1);
  EXPECT_GE(app.awake_until.back(), app.t0 + 20s);
  app.AdvanceTo(app.t0 + 19s);
  EXPECT_TRUE(app.finishes.empty());
  app.AdvanceTo(app.t0 + 20s);
  EXPECT_EQ(app.finishes, (std::vector<bool>{true}));
  EXPECT_EQ(app.wake_syncs, 1);
  EXPECT_EQ(app.EndLine(), "bg-refresh end reason=window stored=0 ready_at_begin=0 ready=1 ms=20000");
}

TEST(BackgroundRefreshRunTest, TheSystemsExpiryEndsItAtOnce) {
  FakeApp app;
  app.ready = true;
  auto tasks = BeginTask(app);
  app.AdvanceTo(app.t0 + 5s);
  tasks->OnExpired(kTask);
  EXPECT_EQ(app.finishes, (std::vector<bool>{true})) << "finished in the expiry's own call";
  app.Pump();
  EXPECT_EQ(app.EndLine(), "bg-refresh end reason=expired stored=0 ready_at_begin=1 ready=1 ms=5000");
  tasks->OnExpired(kTask);
  app.AdvanceTo(app.t0 + 30s);
  EXPECT_EQ(app.finishes.size(), 1u);
}

TEST(BackgroundRefreshRunTest, ItCountsTheMessagesStored) {
  FakeApp app;
  app.Arrive(); // before the task: not counted (nobody listens yet)
  app.ready = true;
  auto tasks = BeginTask(app);
  app.AdvanceTo(app.t0 + 4s);
  app.Arrive();
  app.AdvanceTo(app.t0 + 11s);
  app.Arrive();
  app.AdvanceTo(app.t0 + 20s);
  app.Arrive(); // after the end: not counted
  EXPECT_EQ(app.EndLine(), "bg-refresh end reason=window stored=2 ready_at_begin=1 ready=1 ms=20000");
}

TEST(BackgroundRefreshRunTest, WithoutAnAccountNothingIsAskedFor) {
  FakeApp app;
  app.account = false;
  BackgroundRefreshTasks tasks(app.Ports());
  tasks.OnEnteredBackground();
  EXPECT_TRUE(app.submits.empty());
  app.account = true;
  tasks.OnEnteredBackground();
  EXPECT_EQ(app.submits, (std::vector<std::chrono::seconds>{15min}));
}

// Entering the background asks again only when none of ours is waiting, or ours went in longer ago than the interval:
// each submit moves the earliest begin out, so an app opened every few minutes would postpone it for ever.
TEST(BackgroundRefreshRunTest, EnteringTheBackgroundDoesNotPostponeAWaitingRequest) {
  FakeApp app;
  auto tasks = std::make_shared<BackgroundRefreshTasks>(app.Ports());
  tasks->OnEnteredBackground();
  EXPECT_EQ(app.submits.size(), 1u);
  app.AdvanceTo(app.t0 + 10min);
  tasks->OnEnteredBackground();
  EXPECT_EQ(app.submits.size(), 1u) << "ours is waiting";
  app.AdvanceTo(app.t0 + 16min);
  tasks->OnEnteredBackground();
  EXPECT_EQ(app.submits.size(), 2u) << "ours went in more than the interval ago";
  app.AdvanceTo(app.t0 + 17min);
  tasks->OnBegin(kTask); // the system used it
  tasks->OnExpired(kTask);
  app.Pump(); // the early expiry's own next request
  EXPECT_EQ(app.submits.size(), 3u);
  tasks->OnBegin(kTask + 1);
  tasks->OnExpired(kTask + 1);
  tasks->OnEnteredBackground(); // before the expiry's posted request ran: none of ours is waiting
  EXPECT_EQ(app.submits.size(), 4u);
}

// Background App Refresh turned off: every submit fails; the line is written once per code per run of the app.
TEST(BackgroundRefreshRunTest, ASubmitFailureIsLoggedOncePerCode) {
  FakeApp app;
  app.submit_code = 3;
  BackgroundRefreshTasks tasks(app.Ports());
  tasks.OnEnteredBackground();
  tasks.OnEnteredBackground();
  app.submit_code = 1;
  tasks.OnEnteredBackground();
  tasks.OnEnteredBackground();
  EXPECT_EQ(app.submits.size(), 4u) << "a failed submit leaves none of ours waiting";
  EXPECT_EQ(app.logs, (std::vector<std::string>{"bg-refresh submit failed code=3", "bg-refresh submit failed code=1"}));
}

// How long the app's background work is kept running: to the run's last tick plus the slack, and never more after an
// end (no further call; the window is not shortened, see BackgroundRefreshRun).
TEST(BackgroundRefreshRunTest, KeepAwakeCoversTheRunAndNoMore) {
  const auto slack = BackgroundRefreshRun::kAwakeSlack;
  {
    FakeApp app; // a normal end
    app.ready = true;
    auto tasks = BeginTask(app);
    app.AdvanceTo(app.t0 + 30s);
    EXPECT_EQ(app.awake, (std::vector<std::chrono::milliseconds>{20s + slack}));
  }
  {
    FakeApp app; // not ready
    auto tasks = BeginTask(app);
    app.AdvanceTo(app.t0 + 30s);
    EXPECT_EQ(app.awake, (std::vector<std::chrono::milliseconds>{8s + slack}));
  }
  {
    FakeApp app; // ready late, at 3 s
    auto tasks = BeginTask(app);
    app.AdvanceTo(app.t0 + 2500ms);
    app.ready = true;
    app.AdvanceTo(app.t0 + 30s);
    EXPECT_EQ(app.awake, (std::vector<std::chrono::milliseconds>{8s + slack, 17s + slack}));
  }
  {
    FakeApp app; // the system's expiry at 5 s
    app.ready = true;
    auto tasks = BeginTask(app);
    app.AdvanceTo(app.t0 + 5s);
    tasks->OnExpired(kTask);
    app.AdvanceTo(app.t0 + 30s);
    EXPECT_EQ(app.awake, (std::vector<std::chrono::milliseconds>{20s + slack}));
  }
}

// The ticks land on whole seconds from the begin: a late one does not push the end back.
TEST(BackgroundRefreshRunTest, ALateTickDoesNotMoveTheEnd) {
  FakeApp app;
  app.ready = true;
  auto tasks = BeginTask(app);
  ASSERT_EQ(app.timers.size(), 1u);
  app.timers.front().due += 400ms; // the coordinator was late with the first tick
  app.AdvanceTo(app.t0 + 1400ms);
  ASSERT_EQ(app.timers.size(), 1u);
  EXPECT_EQ(app.timers.front().due, app.t0 + 2s);
  app.AdvanceTo(app.t0 + 20s);
  EXPECT_EQ(app.EndLine(), "bg-refresh end reason=window stored=0 ready_at_begin=1 ready=1 ms=20000");
}

// Messaging goes down during the run (a logout, a reset): it ends at the next tick, failed, not at 20 s with a stale
// success.
TEST(BackgroundRefreshRunTest, MessagingGoingDownEndsItFailed) {
  FakeApp app;
  app.ready = true;
  auto tasks = BeginTask(app);
  app.AdvanceTo(app.t0 + 5500ms);
  app.ready = false;
  app.AdvanceTo(app.t0 + 6s);
  EXPECT_EQ(app.finishes, (std::vector<bool>{false}));
  EXPECT_EQ(app.EndLine(), "bg-refresh end reason=not_ready stored=0 ready_at_begin=1 ready=0 ms=6000");
  app.AdvanceTo(app.t0 + 30s);
  EXPECT_EQ(app.finishes.size(), 1u);
}

// A quit while a run is on: the task ends at once, failed, without waiting for the system's expiry.
TEST(BackgroundRefreshRunTest, ItsDestructionEndsTheTaskFailed) {
  FakeApp app;
  app.ready = true;
  auto tasks = BeginTask(app);
  app.AdvanceTo(app.t0 + 5s);
  tasks.reset();
  EXPECT_EQ(app.finishes, (std::vector<bool>{false}));
  EXPECT_EQ(app.finished_tasks, (std::vector<uint64_t>{kTask}));
  EXPECT_EQ(app.EndLine(), "bg-refresh end reason=shutdown stored=0 ready_at_begin=1 ready=0 ms=5000");
  app.AdvanceTo(app.t0 + 30s);
  EXPECT_EQ(app.finishes.size(), 1u);
}

// The system's expiry comes before the begin it raced reached the UI thread: the task ends, nothing starts later.
TEST(BackgroundRefreshRunTest, AnExpiryBeforeTheBeginRanEndsTheTask) {
  FakeApp app;
  app.ready = true;
  auto tasks = std::make_shared<BackgroundRefreshTasks>(app.Ports());
  tasks->OnBegin(kTask); // posted, not run yet
  tasks->OnExpired(kTask);
  EXPECT_EQ(app.finishes, (std::vector<bool>{true})) << "success is messaging-ready at the end, as for a run";
  app.Pump();
  EXPECT_EQ(app.wake_syncs, 0);
  EXPECT_EQ(app.EndLine(), "bg-refresh end reason=expired stored=0 ready_at_begin=0 ready=1 ms=0");
  app.AdvanceTo(app.t0 + 30s);
  EXPECT_EQ(app.finishes.size(), 1u);
}

// A second task begins while the first run is still on: the first is ended for its own task only, and the new run's
// end is the new task's.
TEST(BackgroundRefreshRunTest, ANewTaskEndsTheOldRunForItsOwnTaskOnly) {
  FakeApp app;
  app.ready = true;
  auto tasks = BeginTask(app);
  app.AdvanceTo(app.t0 + 5s);
  tasks->OnBegin(kTask + 1);
  app.Pump();
  EXPECT_EQ(app.finished_tasks, (std::vector<uint64_t>{kTask}));
  EXPECT_EQ(app.wake_syncs, 2);
  tasks->OnExpired(kTask); // the old task's late expiry: nothing more
  EXPECT_EQ(app.finished_tasks.size(), 1u);
  app.AdvanceTo(app.t0 + 25s);
  EXPECT_EQ(app.finished_tasks, (std::vector<uint64_t>{kTask, kTask + 1}));
}

// The two ends (the run's own, the system's expiry from any thread) race: the platform's Finish runs exactly once.
// Run under ThreadSanitizer too (PLAN step 5).
TEST(FinishOnceTest, TwoThreadsTwoEntriesExactlyOneFinish) {
  constexpr int kRounds = 1000;
  for (int round = 0; round < kRounds; ++round) {
    std::atomic<int> finishes{0};
    FinishOnce once([&](bool) { finishes.fetch_add(1); });
    std::atomic<bool> go{false};
    std::thread expiry([&]() {
      while (!go.load()) {
        std::this_thread::yield();
      }
      once.TryFinish(false);
    });
    go.store(true);
    once.TryFinish(true);
    expiry.join();
    ASSERT_EQ(finishes.load(), 1) << "round " << round;
    EXPECT_TRUE(once.Finished());
  }
}

} // namespace
} // namespace pbr
