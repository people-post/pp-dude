// Android: PowerManager's Battery Saver (PpPowerMonitor.java, ACTION_POWER_SAVE_MODE_CHANGED) → JNI.
// MainActivity starts / stops it; every change reports the whole state.

#include "platform/PowerMonitor.h"

#include <jni.h>
#include <SDL3/SDL.h>

#include <mutex>
#include "platform/types/Names.h"

namespace pp::dude::platform::detail {
namespace {

std::mutex g_sink_mu;
IPowerMonitorBackend::StateSink g_sink;

/** Calls a `()V` method on the SDL activity. */
bool CallActivity(const char* method) {
  auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (env == nullptr || activity == nullptr) {
    return false;
  }
  jclass cls = env->GetObjectClass(activity);
  jmethodID mid = cls ? env->GetMethodID(cls, method, "()V") : nullptr;
  bool ok = false;
  if (mid != nullptr) {
    env->CallVoidMethod(activity, mid);
    ok = !env->ExceptionCheck();
  }
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
  }
  if (cls != nullptr) {
    env->DeleteLocalRef(cls);
  }
  env->DeleteLocalRef(activity);
  return ok;
}

class AndroidPowerMonitorBackend final : public IPowerMonitorBackend {
public:
  ~AndroidPowerMonitorBackend() override { Stop(); }

  bool Start(StateSink sink) override {
    {
      std::lock_guard lock(g_sink_mu);
      g_sink = std::move(sink);
    }
    started_ = CallActivity("startPowerMonitor");
    return started_;
  }

  void Stop() override {
    if (started_) {
      (void)CallActivity("stopPowerMonitor");
      started_ = false;
    }
    std::lock_guard lock(g_sink_mu); // waits out a report in flight
    g_sink = nullptr;
  }

private:
  bool started_ = false;
};

} // namespace

std::unique_ptr<IPowerMonitorBackend> CreatePowerMonitorBackend() {
  return std::make_unique<AndroidPowerMonitorBackend>();
}

} // namespace pp::dude::platform::detail

extern "C" JNIEXPORT void JNICALL Java_dev_pp_1browser_app_PpPowerMonitor_nativeOnLowPower(JNIEnv*, jclass,
                                                                                           jboolean low_power) {
  std::lock_guard lock(pp::dude::platform::detail::g_sink_mu);
  if (pp::dude::platform::detail::g_sink) {
    pp::dude::platform::detail::g_sink(low_power == JNI_TRUE);
  }
}
