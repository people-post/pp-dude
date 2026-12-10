// iOS: asks the system whether PP may use the local network. It browses for the Bonjour type PP's own LAN discovery uses
// (`_pp-mesh._udp`, declared in packaging/ios/Info.plist NSBonjourServices) with Network.framework's NWBrowser, and
// advertises the same type for a few seconds with an NWListener so that, once the permission is there, the browser
// always finds something (the first call raises the system's "Local Network" alert). A refusal shows as
// kDNSServiceErr_PolicyDenied on the browser or the listener, in `waiting` or `failed`. A browser or listener that
// merely reached `ready` proves nothing (iOS starts them before it looks at the permission). The rules that turn those
// events into an answer are in LocalNetworkProbeRules.h (tested). Logged: only the three-way answer and how long it took.
#include "foundation/platform/LocalNetworkAccess.h"

#include "common/Logger.h"
#include "common/PbrCompat.h"
#include "common/runtime/AppRuntime.h"
#include "foundation/platform/LocalNetworkProbeRules.h"

#import <Network/Network.h>
#import <UIKit/UIKit.h>
#include <dns_sd.h>

#include <chrono>
#include <memory>
#include <utility>

namespace pbr {
namespace {

constexpr const char* kServiceType = "_pp-mesh._udp";
constexpr const char* kDomain = "local";
/** The probe's own advertisement: no account data, short-lived (see Finish). */
constexpr const char* kProbeServiceName = "pp-probe";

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
 * alive through the blocks queued on `queue_` and through the handlers of the browser and the listener, all of which
 * end with Finish().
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
    nw_parameters_t parameters = nw_parameters_create();
    if (parameters != nullptr) {
      nw_parameters_set_include_peer_to_peer(parameters, false);
    }
    browser_ = nw_browser_create(descriptor, parameters);
    if (queue_ == nullptr || descriptor == nullptr || browser_ == nullptr) {
      ReleaseObject(descriptor);
      ReleaseObject(parameters);
      ReleaseBrowser();
      Report(LocalNetworkAccess::Unknown);
      return;
    }
    start_ = std::chrono::steady_clock::now();
    auto self = shared_from_this();
    nw_browser_set_queue(browser_, queue_);
    nw_browser_set_state_changed_handler(browser_, ^(nw_browser_state_t state, nw_error_t error) {
      self->OnBrowserState(state, error);
    });
    nw_browser_set_browse_results_changed_handler(browser_, ^(nw_browse_result_t, nw_browse_result_t added, bool) {
      if (added != nullptr) {
        self->rules_.OnBrowseResult();
        self->Check();
      }
    });
    nw_browser_start(browser_);
    ReleaseObject(descriptor);
    ReleaseObject(parameters);
    StartListener(self);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, LocalNetworkProbeRules::kTickMs * NSEC_PER_MSEC), queue_, ^{
      self->Tick();
    });
  }

private:
  template <typename T>
  static void ReleaseObject(T object) {
#if !__has_feature(objc_arc)
    if (object != nullptr) {
      nw_release(object);
    }
#else
    (void)object;
#endif
  }

  void ReleaseBrowser() {
    ReleaseObject(browser_);
    browser_ = nullptr;
  }

  /** Advertises the type so a granted permission is confirmed by the browser finding it; a failure here only loses that. */
  void StartListener(const std::shared_ptr<Probe>& self) {
    nw_parameters_t parameters =
        nw_parameters_create_secure_udp(NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
    if (parameters == nullptr) {
      return;
    }
    nw_parameters_set_include_peer_to_peer(parameters, false);
    listener_ = nw_listener_create(parameters);
    ReleaseObject(parameters);
    if (listener_ == nullptr) {
      return;
    }
    nw_advertise_descriptor_t advertise =
        nw_advertise_descriptor_create_bonjour_service(kProbeServiceName, kServiceType, nullptr);
    if (advertise != nullptr) {
      nw_listener_set_advertise_descriptor(listener_, advertise);
      ReleaseObject(advertise);
    }
    nw_listener_set_queue(listener_, queue_);
    nw_listener_set_new_connection_handler(listener_, ^(nw_connection_t connection) {
      nw_connection_cancel(connection);
    });
    nw_listener_set_state_changed_handler(listener_, ^(nw_listener_state_t state, nw_error_t error) {
      if (state == nw_listener_state_waiting || state == nw_listener_state_failed) {
        self->OnDeniedCandidate(error);
      }
    });
    nw_listener_start(listener_);
  }

  void OnBrowserState(nw_browser_state_t state, nw_error_t error) {
    if (state == nw_browser_state_waiting || state == nw_browser_state_failed) {
      if (IsPolicyDenied(error)) {
        rules_.OnPolicyDenied();
      } else if (state == nw_browser_state_failed) {
        rules_.OnOtherBrowserFailure();
      }
    }
    Check();
  }

  void OnDeniedCandidate(nw_error_t error) {
    if (IsPolicyDenied(error)) {
      rules_.OnPolicyDenied();
    }
    Check();
  }

  /** Reports and tears down once the rules have an answer. */
  void Check() {
    if (finished_ || !rules_.Decision()) {
      return;
    }
    Finish(*rules_.Decision());
  }

  /** Every tick: reads whether the app is in the foreground (UI thread), then feeds the rules on `queue_`. */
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
    if (rules_.OnTick(active)) {
      Check();
      return;
    }
    auto self = shared_from_this();
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, LocalNetworkProbeRules::kTickMs * NSEC_PER_MSEC), queue_, ^{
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
      ReleaseBrowser();
    }
    if (listener_ != nullptr) {
      nw_listener_cancel(listener_);
      ReleaseObject(listener_);
      listener_ = nullptr;
    }
    Report(result);
  }

  void Report(const LocalNetworkAccess result) {
    const auto ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start_).count();
    ProbeLog().info << "Local network access: "
                    << (result == LocalNetworkAccess::Granted  ? "granted"
                        : result == LocalNetworkAccess::Denied ? "denied"
                                                               : "unknown")
                    << " after " << ms << " ms";
    AppRuntime::PostUI([done = std::move(done_), result]() {
      if (done) {
        done(result);
      }
    });
  }

  std::function<void(LocalNetworkAccess)> done_;
  dispatch_queue_t queue_ = nullptr;
  nw_browser_t browser_ = nullptr;
  nw_listener_t listener_ = nullptr;
  LocalNetworkProbeRules rules_;
  std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
  bool finished_ = false;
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

} // namespace pbr
