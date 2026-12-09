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
    ports.keep_awake = [this](const std::chrono::milliseconds window) { awake_until.push_back(now + window); };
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
  tasks.ScheduleNext();
  EXPECT_TRUE(app.submits.empty());
  app.account = true;
  tasks.ScheduleNext();
  EXPECT_EQ(app.submits, (std::vector<std::chrono::seconds>{15min}));
}

TEST(BackgroundRefreshRunTest, ASubmitFailureIsLoggedWithItsCode) {
  FakeApp app;
  app.submit_code = 3;
  BackgroundRefreshTasks tasks(app.Ports());
  tasks.ScheduleNext();
  ASSERT_FALSE(app.logs.empty());
  EXPECT_EQ(app.logs.back(), "bg-refresh submit failed code=3");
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
