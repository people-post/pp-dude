#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include "platform/types/Names.h"

namespace pp::dude::platform {

/**
 * The system's own background refresh: iOS wakes the app now and then to fetch (BGAppRefreshTask,
 * DEV/PLAN-ios-background-fetch-and-receiving.md A). Only the system's side is here: the task's begin and expiry go to
 * the handlers the app sets (its BackgroundRefreshTasks decides everything else), and the app ends the task with
 * Finish. Elsewhere (BackgroundRefresh_Default.cpp) nothing is available and every call does nothing.
 *
 * Each task has an id (never 0): a Finish for a task already ended, or replaced by a newer one, does nothing.
 */
class BackgroundRefresh {
public:
  /** Our task's identifier: Info.plist's BGTaskSchedulerPermittedIdentifiers holds the same string. */
  static constexpr const char* kTaskIdentifier = "pp.inbox.refresh";

  /** The system took our task handler (iOS, registered before launch ended). */
  static bool Available();
  /**
   * `on_begin(task)`: a task began; `on_expired(task)`: the system wants it ended now. Both on any thread (not the UI
   * thread). A task that began before the handlers were set is handed to `on_begin` from this call. Without handlers
   * an expiry ends the task as failed. Empty functions clear them.
   */
  static void SetHandlers(std::function<void(uint64_t task)> on_begin, std::function<void(uint64_t task)> on_expired);
  /** Asks for the next task, not before `earliest` from now (the system decides when): 0, or the system's error code. */
  static long Submit(std::chrono::seconds earliest);
  /** Ends task `task` (success: it did its work). Any thread. */
  static void Finish(uint64_t task, bool success);
};

} // namespace pp::dude::platform
