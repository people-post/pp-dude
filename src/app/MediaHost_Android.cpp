#include "app/MediaHost.h"

#include "common/Logger.h"
#include "media/AudioSession.h"
#include "media/MediaHost.h"
#include "messaging/voice/AudioFilePlayer_Android.h"

#include <optional>
#include <utility>

#include <jni.h>
#include <SDL3/SDL.h>

namespace pbr {

namespace {

using HostAudioState = ::pp::media::HostAudioState;

/**
 * The JNIEnv of the activity's native callback running on this thread (its main thread), if any: the ports media calls
 * from inside one use it, as the callback's own; every other thread takes SDL's.
 */
thread_local JNIEnv* t_callback_env = nullptr;

class CallbackEnvScope {
public:
  explicit CallbackEnvScope(JNIEnv* env) : previous_(t_callback_env) { t_callback_env = env; }
  ~CallbackEnvScope() { t_callback_env = previous_; }
  CallbackEnvScope(const CallbackEnvScope&) = delete;
  CallbackEnvScope& operator=(const CallbackEnvScope&) = delete;

private:
  JNIEnv* previous_;
};

/**
 * MainActivity, for one call into it. The activity's local reference and its class's go when it does: the media
 * threads SDL attached to the VM never detach, so local references made there are never freed otherwise. An
 * exception the call threw is cleared (a pending one would abort the next JNI call).
 */
class ActivityCall {
public:
  ActivityCall() : env_(t_callback_env != nullptr ? t_callback_env : static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv())) {
    if (env_ == nullptr) {
      return;
    }
    activity_ = static_cast<jobject>(SDL_GetAndroidActivity());
    if (activity_ != nullptr) {
      cls_ = env_->GetObjectClass(activity_);
    }
  }
  ~ActivityCall() {
    if (cls_ != nullptr) {
      env_->DeleteLocalRef(cls_);
    }
    if (activity_ != nullptr) {
      env_->DeleteLocalRef(activity_);
    }
  }
  ActivityCall(const ActivityCall&) = delete;
  ActivityCall& operator=(const ActivityCall&) = delete;

  /** Nothing: Java could not be asked (no activity yet, no such method, it threw). */
  std::optional<int> Int(const char* method, const bool arg) {
    jmethodID mid = Method(method, "(Z)I");
    if (mid == nullptr) {
      return std::nullopt;
    }
    const jint out = env_->CallIntMethod(activity_, mid, arg ? JNI_TRUE : JNI_FALSE);
    if (ClearedException()) {
      return std::nullopt;
    }
    return static_cast<int>(out);
  }

  /** Nothing: Java could not be asked (no activity yet, no such method, it threw). */
  std::optional<bool> Bool(const char* method) {
    jmethodID mid = Method(method, "()Z");
    if (mid == nullptr) {
      return std::nullopt;
    }
    const jboolean out = env_->CallBooleanMethod(activity_, mid);
    if (ClearedException()) {
      return std::nullopt;
    }
    return out == JNI_TRUE;
  }

  /**
   * MainActivity.getDeviceVitals(): {power saver, thermal 0..3 or -1, battery percent or -1, charging}. Nothing: Java
   * could not be asked, or gave fewer than four.
   */
  std::optional<DeviceVitals> Vitals() {
    jmethodID mid = Method("getDeviceVitals", "()[I");
    if (mid == nullptr) {
      return std::nullopt;
    }
    auto values = static_cast<jintArray>(env_->CallObjectMethod(activity_, mid));
    ClearedException();
    std::optional<DeviceVitals> out;
    if (values != nullptr && env_->GetArrayLength(values) >= 4) {
      jint read[4] = {0, -1, -1, 0};
      env_->GetIntArrayRegion(values, 0, 4, read);
      out.emplace();
      out->low_power = read[0] != 0;
      out->thermal = read[1];
      out->battery_pct = read[2];
      out->charging = read[3] != 0;
    }
    if (values != nullptr) {
      env_->DeleteLocalRef(values);
    }
    return out;
  }

  /**
   * MainActivity.getAudioState(): {mode, other audio playing, output}, in HostAudioState's enum order. Nothing: Java
   * could not be asked, gave fewer than three, or a value out of range.
   */
  std::optional<HostAudioState> AudioState() {
    jmethodID mid = Method("getAudioState", "()[I");
    if (mid == nullptr) {
      return std::nullopt;
    }
    auto values = static_cast<jintArray>(env_->CallObjectMethod(activity_, mid));
    ClearedException();
    std::optional<HostAudioState> out;
    if (values != nullptr && env_->GetArrayLength(values) >= 3) {
      jint read[3] = {0, 0, 0};
      env_->GetIntArrayRegion(values, 0, 3, read);
      constexpr jint kModes = static_cast<jint>(HostAudioState::Mode::Other) + 1;
      constexpr jint kOutputs = static_cast<jint>(HostAudioState::Output::Other) + 1;
      if (read[0] >= 0 && read[0] < kModes && read[2] >= 0 && read[2] < kOutputs) {
        out.emplace();
        out->mode = static_cast<HostAudioState::Mode>(read[0]);
        out->other_audio_playing = read[1] != 0;
        out->output = static_cast<HostAudioState::Output>(read[2]);
      }
    }
    if (values != nullptr) {
      env_->DeleteLocalRef(values);
    }
    return out;
  }

private:
  jmethodID Method(const char* name, const char* signature) {
    if (cls_ == nullptr) {
      return nullptr;
    }
    jmethodID mid = env_->GetMethodID(cls_, name, signature);
    if (mid == nullptr) {
      env_->ExceptionClear();
    }
    return mid;
  }

  bool ClearedException() {
    if (!env_->ExceptionCheck()) {
      return false;
    }
    env_->ExceptionClear();
    return true;
  }

  JNIEnv* env_ = nullptr;
  jobject activity_ = nullptr;
  jclass cls_ = nullptr;
};

/** MainActivity's AUDIO_OUTCOME_* (keep in step): what a call-audio method did, read back. */
enum class AudioOutcome : int {
  Done = 0,
  NoAudioManager = 1,
  ModeNotSet = 2,
  FocusRefused = 3,
  FocusDelayed = 4,
  NoDevice = 5,
  RouteNotSet = 6,
  NoEarpiece = 7,
};

const char* AudioOutcomeWord(const int outcome) {
  switch (static_cast<AudioOutcome>(outcome)) {
    case AudioOutcome::Done:
      return "done";
    case AudioOutcome::NoAudioManager:
      return "no audio manager";
    case AudioOutcome::ModeNotSet:
      return "the mode did not hold";
    case AudioOutcome::FocusRefused:
      return "audio focus refused";
    case AudioOutcome::FocusDelayed:
      return "audio focus delayed (a phone call has it)";
    case AudioOutcome::NoDevice:
      return "no communication device";
    case AudioOutcome::RouteNotSet:
      return "the route did not take";
    case AudioOutcome::NoEarpiece:
      return "no earpiece: stays on the loudspeaker";
  }
  return "unknown outcome";
}

/**
 * One call-audio method's answer as media's "done" (MediaHost: false = not done), written to the app's log when it is
 * anything but done: logcat alone is not in a shared log. A delayed focus is done — the mode is set and the focus
 * listener hears the gain.
 */
bool CallAudioDone(const char* what, const std::optional<int> outcome) {
  if (!outcome) {
    logging::getLogger("MediaHost").warning << what << ": the activity could not be asked";
    return false;
  }
  if (*outcome == static_cast<int>(AudioOutcome::Done)) {
    return true;
  }
  const bool done = *outcome == static_cast<int>(AudioOutcome::FocusDelayed);
  logging::getLogger("MediaHost").warning << what << ": " << AudioOutcomeWord(*outcome);
  return done;
}

} // namespace

namespace {

/**
 * The voice-message player's two native callbacks (progress, end) bound to PpAudioFilePlayer: the messaging library
 * names no app's class, so the app binds its own, once, before a voice message plays. The class comes from the
 * activity's class loader: FindClass on SDL's native thread sees only the system's classes.
 */
void BindAudioFilePlayerNatives() {
  auto log = logging::getLogger("MediaHost");
  auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  auto* activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (env == nullptr || activity == nullptr) {
    log.warning << "voice player natives not bound: no activity";
    return;
  }
  jclass activity_class = env->GetObjectClass(activity);
  jmethodID get_loader = env->GetMethodID(activity_class, "getClassLoader", "()Ljava/lang/ClassLoader;");
  jobject loader = get_loader != nullptr ? env->CallObjectMethod(activity, get_loader) : nullptr;
  jclass loader_class = env->FindClass("java/lang/ClassLoader");
  jmethodID load_class = loader_class != nullptr
                             ? env->GetMethodID(loader_class, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;")
                             : nullptr;
  jstring name = env->NewStringUTF("dev.pp_browser.app.PpAudioFilePlayer");
  auto* player_class = loader != nullptr && load_class != nullptr
                           ? static_cast<jclass>(env->CallObjectMethod(loader, load_class, name))
                           : nullptr;
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    player_class = nullptr;
  }
  if (player_class == nullptr) {
    log.warning << "voice player natives not bound: PpAudioFilePlayer not found";
  } else if (!pp::messaging::RegisterAudioFilePlayerNatives(env, player_class)) {
    log.warning << "voice player natives not bound: PpAudioFilePlayer lacks its native methods";
  }
  for (jobject ref : {static_cast<jobject>(player_class), static_cast<jobject>(name),
                      static_cast<jobject>(loader_class), loader, static_cast<jobject>(activity_class), activity}) {
    if (ref != nullptr) {
      env->DeleteLocalRef(ref);
    }
  }
}

} // namespace

void InstallMediaHost() {
  MediaHost host;
  host.set_call_audio_mode = [](bool active) {
    return CallAudioDone(active ? "call audio mode on" : "call audio mode off",
                         ActivityCall().Int("setAudioSessionActive", active));
  };
  host.set_speakerphone = [](bool on) {
    return CallAudioDone(on ? "call route speaker" : "call route earpiece",
                         ActivityCall().Int("setVoipSpeakerphoneOn", on));
  };
  host.has_earpiece_route = []() { return ActivityCall().Bool("hasEarpieceRoute"); };
  host.retake_call_audio_focus = []() { return ActivityCall().Bool("retakeCallAudioFocus"); };
  host.read_device_vitals = []() { return ActivityCall().Vitals(); };
  host.read_audio_state = []() -> std::optional<::pp::media::HostAudioState> {
    ActivityCall call;
    // Temporary, until comms' reconciliation wants MODE_NORMAL on a device without an earpiece (the call's mode there,
    // setAudioSessionActive): read back, it would be mended and reported as lost all call long. Such a device answers
    // "cannot tell" and mends on the OS's notices, as before.
    if (call.Bool("hasEarpieceRoute") != std::optional<bool>(true)) {
      return std::nullopt;
    }
    return call.AudioState();
  };
  SetMediaHost(std::move(host));
  BindAudioFilePlayerNatives();
}

} // namespace pbr

/**
 * MainActivity's call audio-focus listener (main thread): AudioManager's AUDIOFOCUS_* change, for media's session
 * (AudioFocusInterruption reads it).
 */
extern "C" JNIEXPORT void JNICALL Java_dev_pp_1browser_app_MainActivity_nativeOnCallAudioFocus(JNIEnv* env, jclass,
                                                                                               jint focus_change) {
  pbr::CallbackEnvScope scope(env);
  pbr::AudioSession::NotifyHostCallAudioFocus(focus_change);
}

/** MainActivity.onResume (main thread): the user is back; a call's focus lost for good is asked for again. */
extern "C" JNIEXPORT void JNICALL Java_dev_pp_1browser_app_MainActivity_nativeRetakeCallAudioFocus(JNIEnv* env,
                                                                                                   jclass) {
  pbr::CallbackEnvScope scope(env);
  pbr::AudioSession::NotifyHostResumed();
}
