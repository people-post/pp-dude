// iOS and macOS: NSProcessInfo's low-power mode and its power-state notification.

#include "platform/PowerMonitor.h"

#import <Foundation/Foundation.h>

#include <mutex>
#include "platform/types/Names.h"

namespace pp::dude::platform::detail {
namespace {

bool LowPowerModeEnabled() {
  if (@available(macOS 12.0, iOS 9.0, *)) {
    return [[NSProcessInfo processInfo] isLowPowerModeEnabled];
  }
  return false;
}

class DarwinPowerMonitorBackend final : public IPowerMonitorBackend {
public:
  ~DarwinPowerMonitorBackend() override { Stop(); }

  bool Start(StateSink sink) override {
    {
      std::lock_guard lock(mu_);
      sink_ = std::move(sink);
    }
    observer_ = [[NSNotificationCenter defaultCenter] addObserverForName:NSProcessInfoPowerStateDidChangeNotification
                                                                  object:nil
                                                                   queue:nil
                                                              usingBlock:^(NSNotification*) {
                                                                Report();
                                                              }];
    Report(); // the current state at once
    return true;
  }

  void Stop() override {
    if (observer_ != nil) {
      [[NSNotificationCenter defaultCenter] removeObserver:observer_];
      observer_ = nil;
    }
    std::lock_guard lock(mu_); // waits out a report in flight
    sink_ = nullptr;
  }

private:
  void Report() {
    std::lock_guard lock(mu_);
    if (sink_) {
      sink_(LowPowerModeEnabled());
    }
  }

  std::mutex mu_;
  StateSink sink_;
  id observer_ = nil;
};

} // namespace

std::unique_ptr<IPowerMonitorBackend> CreatePowerMonitorBackend() {
  return std::make_unique<DarwinPowerMonitorBackend>();
}

} // namespace pp::dude::platform::detail
