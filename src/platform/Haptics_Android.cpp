#include "platform/Haptics.h"

#include <SDL3/SDL_system.h>
#include <jni.h>
#include "platform/types/Names.h"

namespace pp::dude::platform {

/** MainActivity.playHaptic(int): 0 confirm, 1 long press, 2 tick. */
void PlayHaptic(const Haptic kind) {
  JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  if (env == nullptr) {
    return;
  }
  jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (activity == nullptr) {
    return;
  }
  jint code = 0;
  switch (kind) {
    case Haptic::Confirm:
      code = 0;
      break;
    case Haptic::LongPress:
      code = 1;
      break;
    case Haptic::Tick:
      code = 2;
      break;
  }
  if (jclass cls = env->GetObjectClass(activity); cls != nullptr) {
    if (jmethodID mid = env->GetMethodID(cls, "playHaptic", "(I)V"); mid != nullptr) {
      env->CallVoidMethod(activity, mid, code);
      if (env->ExceptionCheck()) {
        env->ExceptionClear();
      }
    } else {
      env->ExceptionClear();
    }
    env->DeleteLocalRef(cls);
  }
  env->DeleteLocalRef(activity);
}

} // namespace pp::dude::platform
