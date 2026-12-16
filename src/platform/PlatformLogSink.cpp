#include "platform/PlatformLogSink.h"

#include "platform/ProductBranding.h"
#include "common/Logger.h"
#include "platform/types/Names.h"

#include <filesystem>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <mutex>
#include <string>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

#include <SDL3/SDL.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#include <os/log.h>
#endif
#endif

namespace pp::dude::platform {

namespace {

#if defined(__APPLE__) && TARGET_OS_IPHONE
std::mutex g_file_mu;
FILE* g_log_file = nullptr;

const char* LevelTag(logging::Level level) {
  switch (level) {
    case logging::kLevelDebug:
      return "D";
    case logging::Level::INFO:
      return "I";
    case logging::Level::WARNING:
      return "W";
    case logging::kLevelError:
    case logging::Level::CRITICAL:
      return "E";
  }
  return "I";
}

// Log files carry ids and addresses: owner-only like the main log (PB-062). No-op on Windows ACLs.
void MakeOwnerOnly(const std::string& path) {
  std::error_code ec;
  std::filesystem::permissions(path, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
                               std::filesystem::perm_options::replace, ec);
}

/** A debug log from earlier launches above this size moves to `pp-browser-debug.1.log` (one kept). */
constexpr std::uintmax_t kIosLogRotateBytes = 2 * 1024 * 1024;

void RotateIosLogIfLarge(const std::string& path) {
  std::error_code ec;
  const std::uintmax_t size = std::filesystem::file_size(path, ec);
  if (ec || size <= kIosLogRotateBytes) {
    return;
  }
  const std::string rotated = path.substr(0, path.size() - 4) + ".1.log"; // path ends in ".log"
  std::filesystem::rename(path, rotated, ec);
  if (ec) {
    std::filesystem::remove(path, ec);
  }
}

void EnsureIosLogFile() {
  if (g_log_file) {
    return;
  }
  if (char* pref = SDL_GetPrefPath("dev.pp-browser", "pp-browser")) {
    const std::string path = std::string(pref) + "pp-browser-debug.log";
    SDL_free(pref);
    RotateIosLogIfLarge(path);
    g_log_file = std::fopen(path.c_str(), "a");
    if (g_log_file) {
      MakeOwnerOnly(path);
      std::fprintf(g_log_file, "---- pp-browser log open ----\n");
      std::fflush(g_log_file);
    }
  }
}

void WriteIosLog(logging::Level level, const std::string& message) {
  EnsureIosLogFile();
  const char* tag = LevelTag(level);
  os_log_type_t os_type = OS_LOG_TYPE_INFO;
  switch (level) {
    case logging::kLevelDebug:
      os_type = OS_LOG_TYPE_DEBUG;
      break;
    case logging::Level::INFO:
      os_type = OS_LOG_TYPE_INFO;
      break;
    case logging::Level::WARNING:
      os_type = OS_LOG_TYPE_DEFAULT;
      break;
    case logging::kLevelError:
    case logging::Level::CRITICAL:
      os_type = OS_LOG_TYPE_ERROR;
      break;
  }
  os_log_with_type(OS_LOG_DEFAULT, os_type, "[%{public}s] %{public}s", kProductLogTag, message.c_str());
  std::fprintf(stderr, "[%s][%s] %s\n", kProductLogTag, tag, message.c_str());
  std::lock_guard<std::mutex> lock(g_file_mu);
  if (g_log_file) {
    std::fprintf(g_log_file, "[%s] %s\n", tag, message.c_str());
    std::fflush(g_log_file);
  }
}
#endif

class PlatformLogHandler : public logging::Handler {
public:
  void emit(logging::Level level, const std::string& /*loggerName*/, const std::string& message) override {
    if (level < level_) {
      return;
    }
#if defined(__ANDROID__)
    int priority = ANDROID_LOG_INFO;
    switch (level) {
      case logging::kLevelDebug:
        priority = ANDROID_LOG_DEBUG;
        break;
      case logging::Level::INFO:
        priority = ANDROID_LOG_INFO;
        break;
      case logging::Level::WARNING:
        priority = ANDROID_LOG_WARN;
        break;
      case logging::kLevelError:
        priority = ANDROID_LOG_ERROR;
        break;
      case logging::Level::CRITICAL:
        priority = ANDROID_LOG_FATAL;
        break;
    }
    __android_log_write(priority, kProductLogTag, message.c_str());
#elif defined(__APPLE__) && TARGET_OS_IPHONE
    WriteIosLog(level, message);
#else
    std::cout << message << std::endl;
#endif
  }
};

/** SDL's log level as the app logger's. */
logging::Level SdlLevel(SDL_LogPriority priority) {
  switch (priority) {
    case SDL_LOG_PRIORITY_WARN:
      return logging::Level::WARNING;
    case SDL_LOG_PRIORITY_ERROR:
      return logging::kLevelError;
    case SDL_LOG_PRIORITY_CRITICAL:
      return logging::Level::CRITICAL;
    case SDL_LOG_PRIORITY_INFO:
      return logging::Level::INFO;
    default: // trace, verbose, debug
      return logging::kLevelDebug;
  }
}

/**
 * SDL_Log's lines into the app logger ("SDL"), so the file log has them too: SDL's own, and the libraries' that log
 * through SDL (pp-cpp-comms' media and audio code does). SDL's priority filter still applies first. No handler of the
 * app logger calls SDL_Log, so nothing loops.
 */
void SDLCALL ForwardSdlLog(void* /*userdata*/, int /*category*/, SDL_LogPriority priority, const char* message) {
  if (message == nullptr) {
    return;
  }
  static logging::Logger logger = logging::getLogger("SDL");
  const logging::Level level = SdlLevel(priority);
  switch (level) {
    case logging::kLevelDebug:
      logger.debug << message;
      break;
    case logging::Level::INFO:
      logger.info << message;
      break;
    case logging::Level::WARNING:
      logger.warning << message;
      break;
    default:
      logger.error << message;
      break;
  }
}

} // namespace

void InstallPlatformLogSink() {
  static bool installed = false;
  if (installed) {
    return;
  }
  installed = true;

  // Mobile: add a platform handler (logcat / os_log + file).
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
  logging::getRootLogger().addHandler(std::make_shared<PlatformLogHandler>());
#endif
  // Every platform: SDL_Log reaches the console, the platform log and the file log through the app logger.
  SDL_SetLogOutputFunction(ForwardSdlLog, nullptr);
}

} // namespace pp::dude::platform
