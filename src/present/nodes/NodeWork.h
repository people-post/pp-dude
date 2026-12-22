#pragma once

#include "common/runtime/AppRuntime.h"

#include <functional>
#include <memory>
#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The engine's node calls block (the list file, Amp): one page's calls run on a worker, one at a time, and their answer
 * comes back on the UI thread, unless the page went or opened something else meanwhile. UI thread.
 */
class NodeWork {
public:
  /** `busy`: told when a call starts and ends (the page's buttons wait). */
  explicit NodeWork(std::function<void(bool)> busy = {}) : busy_(std::move(busy)) {}
  ~NodeWork() { *alive_ = false; }
  NodeWork(const NodeWork&) = delete;
  NodeWork& operator=(const NodeWork&) = delete;

  bool Busy() const { return running_; }
  /** What the page shows changed (another node, closed): an answer for what it showed before does nothing. */
  void Forget() { ++generation_; }

  /** Runs `call` on a worker unless one runs; then `done` with its answer. False when one ran already. */
  template <typename T>
  bool Run(std::function<T()> call, std::function<void(T)> done) {
    if (running_) {
      return false;
    }
    running_ = true;
    if (busy_) {
      busy_(true);
    }
    std::weak_ptr<bool> alive = alive_;
    const bool posted = AppRuntime::PostWorkerNormal(
        [this, alive, call = std::move(call), done = std::move(done), generation = generation_]() mutable {
          T answer = call();
          AppRuntime::PostUI([this, alive, answer = std::move(answer), done = std::move(done), generation]() mutable {
            if (auto live = alive.lock(); !live || !*live) {
              return;
            }
            running_ = false;
            if (busy_) {
              busy_(false);
            }
            if (generation == generation_) {
              done(std::move(answer));
            }
          });
        });
    if (!posted) {
      running_ = false; // the app is closing: no worker takes it
      if (busy_) {
        busy_(false);
      }
    }
    return posted;
  }

private:
  std::function<void(bool)> busy_;
  bool running_ = false;
  unsigned generation_ = 0;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

} // namespace pp::dude::present
