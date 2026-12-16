#include "platform/OneShotSound.h"

#include "common/Logger.h"

#import <AudioToolbox/AudioToolbox.h>

#include <map>
#include <mutex>
#include "platform/types/Names.h"

namespace pp::dude::platform {

namespace {

std::mutex g_mu;
/** One system sound per file, made on first use and kept (the app plays a few short files, each over and over). */
std::map<std::string, SystemSoundID>& Sounds() {
  static std::map<std::string, SystemSoundID> sounds;
  return sounds;
}

} // namespace

OneShotSoundRoute CurrentOneShotSoundRoute() {
  return OneShotSoundRoute::SystemSound;
}

bool PlaySystemSoundOnce(const std::string& path) {
  if (path.empty()) {
    return false;
  }
  SystemSoundID sound = 0;
  {
    std::lock_guard lock(g_mu);
    auto it = Sounds().find(path);
    if (it == Sounds().end()) {
      CFURLRef url = CFURLCreateFromFileSystemRepresentation(
          kCFAllocatorDefault, reinterpret_cast<const UInt8*>(path.c_str()), static_cast<CFIndex>(path.size()), false);
      if (!url) {
        return false;
      }
      SystemSoundID made = 0;
      const OSStatus status = AudioServicesCreateSystemSoundID(url, &made);
      CFRelease(url);
      if (status != kAudioServicesNoError || made == 0) {
        logging::getLogger("OneShotSound").warning << "OneShotSound: no system sound from " << path
                                                   << " status=" << status;
        return false;
      }
      it = Sounds().emplace(path, made).first;
    }
    sound = it->second;
  }
  // The system plays it on its own: it follows the ring / silent switch and does not touch the app's audio session.
  AudioServicesPlaySystemSound(sound);
  return true;
}

} // namespace pp::dude::platform
