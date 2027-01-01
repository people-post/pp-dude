#include "platform/os/OsSoundOutput.h"

#import <AVFoundation/AVFoundation.h>

#include "common/runtime/AppRuntime.h"

#include <mutex>
#include "platform/types/Names.h"

namespace pp::dude::platform::os {

namespace {

std::mutex g_mu;
std::function<void()> g_on_lost; // g_mu
id g_observer = nil;             // g_mu: the notification center's, kept for the app's life

/** A device the user wears or connects: losing it would move the sound to the loudspeaker. */
bool PersonalOutput(AVAudioSessionRouteDescription* route) {
  for (AVAudioSessionPortDescription* port in route.outputs) {
    NSString* type = port.portType;
    if ([type isEqualToString:AVAudioSessionPortHeadphones] || [type isEqualToString:AVAudioSessionPortBluetoothA2DP] ||
        [type isEqualToString:AVAudioSessionPortBluetoothHFP] || [type isEqualToString:AVAudioSessionPortBluetoothLE] ||
        [type isEqualToString:AVAudioSessionPortUSBAudio] || [type isEqualToString:AVAudioSessionPortCarAudio]) {
      return true;
    }
  }
  return false;
}

} // namespace

bool PlaysSoundOffScreen() {
  return true;
}

void SetOnSoundOutputLost(std::function<void()> on_lost) {
  std::lock_guard lock(g_mu);
  g_on_lost = std::move(on_lost);
  if (g_observer != nil) {
    return;
  }
  g_observer = [[[NSNotificationCenter defaultCenter]
      addObserverForName:AVAudioSessionRouteChangeNotification
                  object:nil
                   queue:nil
              usingBlock:^(NSNotification* note) {
                NSNumber* reason = note.userInfo[AVAudioSessionRouteChangeReasonKey];
                AVAudioSessionRouteDescription* before = note.userInfo[AVAudioSessionRouteChangePreviousRouteKey];
                if (reason == nil ||
                    reason.unsignedIntegerValue != AVAudioSessionRouteChangeReasonOldDeviceUnavailable ||
                    before == nil || !PersonalOutput(before)) {
                  return;
                }
                AppRuntime::PostUI([]() {
                  std::function<void()> on_lost;
                  {
                    std::lock_guard lock(g_mu);
                    on_lost = g_on_lost;
                  }
                  if (on_lost) {
                    on_lost();
                  }
                });
              }] retain];
}

} // namespace pp::dude::platform::os
