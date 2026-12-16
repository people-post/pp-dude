#include "platform/CameraCapture.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

// Desktop: no camera entry in the composer, so this is only reached by mistake; say so rather than hang.
void ShowCameraCapture(SDL_Window* /*window*/, CameraCaptureKind /*kind*/, int /*max_video_seconds*/,
                       uint64_t /*max_video_bytes*/, CameraCaptureCallback callback,
                       std::function<void(const std::string& name)> /*on_preparing*/) {
  if (callback) {
    callback(CameraCaptureOutcome::Unavailable, {});
  }
}

std::string CaptureScratchDir() {
  return {};
}

} // namespace pp::dude::platform
