#include "app/Application.h"
#include "app/Bootstrap.h"
#include "app/DebugLogHistory.h"
#include "app/MediaHost.h"
#include "common/Logger.h"
#include "common/StartupTiming.h"
#include "common/runtime/AppRuntime.h"
#include "live/types/LiveHealth.h"
#include "live/LiveMobility.h"
#include "core/product/AppPaths.h"
#include "platform/IncomingLink.h"
#include "present/settings/UiPerfTestController.h"
#include "core/diagnostics/LogFile.h"
#include "core/product/Platform.h"
#include "core/product/PlatformLogDefaults.h"
#include "platform/PlatformLogSink.h"
#include "platform/PlatformStartupHints.h"
#include "platform/PlatformHooks.h"
#include "core/product/AppVersion.h"
#include "core/product/BuildInfo.h"
#include "core/product/DevTools.h"
#include "platform/AppProductIdentity.h"
#include "platform/ProductBranding.h"
#include "platform/os/OsBrokenPipe.h"

#include <SDL3/SDL_main.h>

#include <cstdlib>
#include <cstring>

namespace {

bool EnvTruthy(const char* name) {
  const char* value = std::getenv(name);
  if (value == nullptr || value[0] == '\0') {
    return false;
  }
  return std::strcmp(value, "0") != 0 && std::strcmp(value, "false") != 0 && std::strcmp(value, "FALSE") != 0;
}

const char* LevelName(pbr::logging::Level level) {
  switch (level) {
    case pbr::logging::kLevelDebug:
      return "DEBUG";
    case pbr::logging::Level::INFO:
      return "INFO";
    case pbr::logging::Level::WARNING:
      return "WARNING";
    case pbr::logging::kLevelError:
      return "ERROR";
    case pbr::logging::Level::CRITICAL:
      return "CRITICAL";
  }
  return "UNKNOWN";
}

} // namespace

int main(int argc, char** argv) {
  // Before anything below resolves a path, opens the log or installs the crash handler: they use the app's names.
  pbr::InstallAppProductIdentity();
  // Before anything opens a pipe or a socket.
  pp::dude::platform::os::IgnoreBrokenPipeSignal();
  bool debug_mode = false;
  bool startup_timing = EnvTruthy("PP_BROWSER_STARTUP_TIMING");
  std::string profile_override;
  std::string pin;
  std::string log_file_override;
  bool log_file_enabled = true;

  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--debug") == 0) {
      debug_mode = true;
    } else if (std::strcmp(argv[i], "--ui-perf-test") == 0) {
      pp::dude::present::UiPerfTestController::
          RequestOpenAtStartup(); // developer builds only: open Settings -> About -> Engine test page
    } else if (std::strcmp(argv[i], "--ui-perf-test-stress") == 0) {
      pp::dude::present::UiPerfTestController::RequestOpenAtStartup(
          true); // same page, starting on the 2000-row stress list
    } else if (std::strcmp(argv[i], "--startup-timing") == 0) {
      startup_timing = true;
    } else if (std::strcmp(argv[i], "--profile") == 0 && i + 1 < argc) {
      profile_override = argv[i + 1];
      ++i;
    } else if (std::strcmp(argv[i], "--pin") == 0 && i + 1 < argc) {
      pin = argv[i + 1];
      ++i;
    } else if (std::strcmp(argv[i], "--log-file") == 0 && i + 1 < argc) {
      log_file_override = argv[i + 1];
      ++i;
    } else if (std::strcmp(argv[i], "--no-log-file") == 0) {
      log_file_enabled = false;
    } else if (std::strcmp(argv[i], "--mobility") == 0 && i + 1 < argc) {
      pbr::SetMobilityCliOverride(argv[i + 1]); // call path mobility class (dogfood / lab)
      ++i;
    } else if (std::strncmp(argv[i], "--mobility=", 11) == 0) {
      pbr::SetMobilityCliOverride(argv[i] + 11);
    } else if (pbr::IncomingLink::DeliverIfCardFile(argv[i])) {
      // a .ppcard the desktop opened with the app
    } else if (pbr::IncomingLink::LooksLikeLink(argv[i])) {
      pbr::IncomingLink::Deliver(argv[i]); // a desktop launcher's %u: an invite link opened with the app
    }
  }

  auto root = pbr::logging::getRootLogger();
  const auto default_level = pp::core::DefaultRootLogLevel(debug_mode);
  root.setLevel(default_level);
  pbr::logging::setEmitFloor(pp::core::DefaultEmitFloor(debug_mode));
  pbr::SetLiveDiagnosticsCliOverride(debug_mode);
  // Install early so [startup] marks reach logcat before Bootstrap.
  pbr::InstallPlatformLogSink();
  if (startup_timing) {
    pp::logging::EnableStartupTimingLogs();
  }
  (void)pp::logging::StartupEpoch();
  pp::logging::StartupMark("main_enter");
  root.info << "Logging level set to " << LevelName(root.getLevel())
            << " emit_floor=" << LevelName(pbr::logging::getEmitFloor())
            << (startup_timing ? " (startup timing enabled)" : "");

  if (!pbr::Platform::EarlyInit()) {
    root.error << "Platform early init failed";
    return 1;
  }
  pp::logging::StartupMark("after_early_init");

  // Path providers before anything resolves AppPaths::DataDir(): without this the
  // desktop default answers, which on Android is a relative path in a read-only cwd,
  // so the log file below was silently disabled there (B94).
  // Bootstrap::Run registers again; that is idempotent.
  pbr::PlatformHooks::Register();
  // Media's host ports (CR023 step 5), before anything starts a call's audio.
  pbr::InstallMediaHost();

  if (log_file_enabled) {
    const std::string log_path = pbr::LogFile::Install(
        log_file_override.empty() ? pbr::LogFile::DefaultPath(pbr::AppPaths::DataDir()) : log_file_override);
    if (!log_path.empty()) {
      // WARNING so the header survives the desktop default level (every log starts with it).
      root.warning << "Log file " << log_path << " version=" << pp::core::AppVersionString()
                   << " level=" << LevelName(root.getLevel());
      pbr::PruneDebugLogHistory(log_path);
    }
  }

  // Which build this is, so a run log names it. WARNING like the header above, so it survives the desktop default
  // level. The commit, tag and version are the build's own words, no user data (DiagLine takes no runtime text).
  root.warning << "app.build version=" << pp::core::AppVersionString() << " commit=" << pp::core::BuildCommit()
               << " tag=" << (*pp::core::BuildTag() != '\0' ? pp::core::BuildTag() : "-");

  if (!profile_override.empty()) {
    root.warning << "Using profile label '" << profile_override
                 << "' (dev isolation; multi-profile UI is not shipped yet)";
  }

  pbr::BootstrapOptions options;
  options.argc = argc;
  options.argv = argv;
  options.profile_override = profile_override;
  options.pin = pin;

  // Construct Application first so its ProductStack is process-owned before Bootstrap opens the profile on it.
  pbr::Application app;

  auto bootstrap_result = [&] {
    pp::logging::StartupPhase phase("Bootstrap::Run");
    return pbr::Bootstrap::Run(options, app.Product(), app.Secrets());
  }();
  if (!bootstrap_result) {
    root.error << pbr::kProductName << ": " << bootstrap_result.error().message;
    return 1;
  }

  app.Store().Initialize(std::move(bootstrap_result.value()));
  // A PIN given at bootstrap unlocked the vault before the store existed: pick up the typed keys now.
  if (auto applied = app.Store().ApplyConfigSecrets(); !applied) {
    root.warning << "config secrets not applied: " << applied.error().message;
  } else if (app.Store().ConfigSecretsReady()) {
    root.info << "config secrets applied at startup"; // CI's PIN smoke run looks for this line
  }
  pp::logging::StartupMark("after_session_store");

  if (![&] {
        pp::logging::StartupPhase phase("Application::Initialize");
        return app.Initialize(pbr::kProductName);
      }()) {
    root.error << pbr::kProductName << ": failed to initialize." << pbr::InitFailureHint();
    return 1;
  }
  pp::logging::StartupMark("enter_Application::Run");
  app.Run();
  app.Shutdown();
  return 0;
}
