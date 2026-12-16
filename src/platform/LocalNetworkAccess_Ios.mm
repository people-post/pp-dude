// iOS: asks the system whether PP may use the local network by browsing for the Bonjour type PP's own LAN discovery uses
// (`_pp-mesh._udp`, declared in packaging/ios/Info.plist NSBonjourServices) with Network.framework's NWBrowser. The
// browser raises the system's "Local Network" alert the first time; after a refusal it goes to `.waiting` / `.failed`
// with kDNSServiceErr_PolicyDenied at once. Nothing here is logged beyond the three-way answer.
#include "platform/LocalNetworkAccess.h"

#include "common/Logger.h"
#include "platform/types/Names.h"
#include "common/runtime/AppRuntime.h"

#import <Network/Network.h>
#import <UIKit/UIKit.h>
#include <dns_sd.h>

#include <memory>
#include <utility>

namespace pp::dude::platform {
namespace {

constexpr const char* kServiceType = "_pp-mesh._udp";
constexpr const char* kDomain = "local";
constexpr int kTickMs = 500;
/** Time with the app in the foreground (the system's alert takes it out of it) without a decisive state: Unknown. */
constexpr int kTimeoutActiveMs = 10000;
/** However long the app stayed inactive, the probe ends here. */
constexpr int kTimeoutTotalMs = 120000;
/** A refusal must stand this long with the app in the foreground before it counts (the state while the alert is up is not trusted). */
constexpr int kDeniedSettleMs = 1500;

logging::Logger& ProbeLog() {
  static logging::Logger log = logging::getLogger("LocalNetwork");
  return log;
}

bool IsPolicyDenied(nw_error_t error) {
  return error != nullptr && nw_error_get_error_domain(error) == nw_error_domain_dns &&
         nw_error_get_error_code(error) == kDNSServiceErr_PolicyDenied;
}

/**
 * One probe. Everything but the start runs on `queue_`, so no lock; `done_` is posted to the UI thread. It keeps itself
 * alive through the blocks queued on `queue_` and through the browser's handlers, both of which end with Finish().
 */
class Probe : public std::enable_shared_from_this<Probe> {
public:
  explicit Probe(std::function<void(LocalNetworkAccess)> done) : done_(std::move(done)) {}

  ~Probe() {
#if !__has_feature(objc_arc)
    if (queue_ != nullptr) {
      dispatch_release(queue_);
    }
#endif
  }

  void Start() {
    queue_ = dispatch_queue_create("pp.local-network-probe", DISPATCH_QUEUE_SERIAL);
    nw_browse_descriptor_t descriptor = nw_browse_descriptor_create_bonjour_service(kServiceType, kDomain);
    browser_ = nw_browser_create(descriptor, nullptr);
    if (queue_ == nullptr || descriptor == nullptr || browser_ == nullptr) {
      ReleaseBrowser(descriptor);
      Report(LocalNetworkAccess::Unknown);
      return;
    }
    auto self = shared_from_this();
    nw_browser_set_queue(browser_, queue_);
    nw_browser_set_state_changed_handler(browser_, ^(nw_browser_state_t state, nw_error_t error) {
      self->OnState(state, error);
    });
    nw_browser_set_browse_results_changed_handler(browser_, ^(nw_browse_result_t, nw_browse_result_t, bool) {
      self->Finish(LocalNetworkAccess::Granted);
    });
    nw_browser_start(browser_);
#if !__has_feature(objc_arc)
    nw_release(descriptor);
#endif
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, kTickMs * NSEC_PER_MSEC), queue_, ^{
      self->Tick();
    });
  }

private:
  void ReleaseBrowser(nw_browse_descriptor_t descriptor) {
#if !__has_feature(objc_arc)
    if (descriptor != nullptr) {
      nw_release(descriptor);
    }
    if (browser_ != nullptr) {
      nw_release(browser_);
    }
#else
    (void)descriptor;
#endif
    browser_ = nullptr;
  }

  void OnState(nw_browser_state_t state, nw_error_t error) {
    if (finished_) {
      return;
    }
    switch (state) {
      case nw_browser_state_ready:
        Finish(LocalNetworkAccess::Granted);
        return;
      case nw_browser_state_waiting:
      case nw_browser_state_failed:
        if (IsPolicyDenied(error)) {
          if (!denied_) {
            denied_ = true;
            denied_at_active_ms_ = active_ms_; // counted in foreground time: see kDeniedSettleMs
          }
        } else if (state == nw_browser_state_failed) {
          Finish(LocalNetworkAccess::Unknown);
        }
        return;
      default:
        denied_ = false;
        return;
    }
  }

  /** Every kTickMs: reads whether the app is in the foreground (UI thread), then OnTick on `queue_`. */
  void Tick() {
    if (finished_) {
      return;
    }
    auto self = shared_from_this();
    dispatch_async(dispatch_get_main_queue(), ^{
      const bool active = [UIApplication sharedApplication].applicationState == UIApplicationStateActive;
      dispatch_async(self->queue_, ^{
        self->OnTick(active);
      });
    });
  }

  void OnTick(const bool active) {
    if (finished_) {
      return;
    }
    total_ms_ += kTickMs;
    if (active) {
      active_ms_ += kTickMs;
      if (denied_ && active_ms_ - denied_at_active_ms_ >= kDeniedSettleMs) {
        Finish(LocalNetworkAccess::Denied);
        return;
      }
    }
    if (active_ms_ >= kTimeoutActiveMs || total_ms_ >= kTimeoutTotalMs) {
      Finish(LocalNetworkAccess::Unknown);
      return;
    }
    auto self = shared_from_this();
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, kTickMs * NSEC_PER_MSEC), queue_, ^{
      self->Tick();
    });
  }

  void Finish(const LocalNetworkAccess result) {
    if (finished_) {
      return;
    }
    finished_ = true;
    if (browser_ != nullptr) {
      nw_browser_cancel(browser_);
      ReleaseBrowser(nullptr);
    }
    Report(result);
  }

  void Report(const LocalNetworkAccess result) {
    ProbeLog().info << "Local network access: "
                    << (result == LocalNetworkAccess::Granted  ? "granted"
                        : result == LocalNetworkAccess::Denied ? "denied"
                                                               : "unknown");
    AppRuntime::PostUI([done = std::move(done_), result]() {
      if (done) {
        done(result);
      }
    });
  }

  std::function<void(LocalNetworkAccess)> done_;
  dispatch_queue_t queue_ = nullptr;
  nw_browser_t browser_ = nullptr;
  bool finished_ = false;
  bool denied_ = false;
  int active_ms_ = 0;
  int total_ms_ = 0;
  int denied_at_active_ms_ = 0;
};

} // namespace

void ProbeLocalNetworkAccess(std::function<void(LocalNetworkAccess)> done) {
  if (!done) {
    return;
  }
  std::make_shared<Probe>(std::move(done))->Start();
}

bool OpenAppSettingsPage() {
  __block bool opened = false;
  void (^open)(void) = ^{
    NSURL* url = [NSURL URLWithString:UIApplicationOpenSettingsURLString];
    if (url == nil || ![[UIApplication sharedApplication] canOpenURL:url]) {
      return;
    }
    opened = true;
    [[UIApplication sharedApplication] openURL:url options:@{} completionHandler:nil];
  };
  if ([NSThread isMainThread]) {
    open();
  } else {
    dispatch_sync(dispatch_get_main_queue(), open);
  }
  return opened;
}

} // namespace pp::dude::platform
