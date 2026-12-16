#include "core/runtime/BackgroundSyncScheduler.h"

#if defined(__ANDROID__)
#include <jni.h>
#include "platform/types/Names.h"

extern "C" JNIEXPORT void JNICALL Java_dev_pp_1browser_app_PpPushBridge_nativeOnPushWake(JNIEnv*, jclass) {
  pp::dude::platform::BackgroundSyncScheduler::Instance().RequestWakeSync();
}

extern "C" JNIEXPORT void JNICALL Java_dev_pp_1browser_app_PpPushBridge_nativeOnCallWake(JNIEnv*, jclass) {
  pp::dude::platform::BackgroundSyncScheduler::Instance().RequestUrgentWakeSync();
}
#endif
