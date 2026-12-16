#include "platform/os/OsThreadStackDump.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>
#include "platform/types/Names.h"

// B79: the first-present watchdog calls this while the UI thread may be stuck; it must come back and
// leave the other threads running. Output goes to stderr and is not checked here.
TEST(ThreadStackDumpTest, DumpsAndReturnsWithOtherThreadsAlive) {
  std::atomic<bool> stop{false};
  std::atomic<int> ticks{0};
  std::thread worker([&] {
    while (!stop.load()) {
      ++ticks;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  });
  pp::dude::platform::os::DumpAllThreadStacks();
  const int before = ticks.load();
  // Wait for the next tick instead of a fixed 50 ms: under a loaded machine the worker may not be scheduled that soon
  // (seen under `ctest -j8`: 43 vs 43). A worker that really stopped still fails, after the deadline.
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (ticks.load() <= before && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  EXPECT_GT(ticks.load(), before) << "the worker must keep running after being signalled";
  stop = true;
  worker.join();
}
