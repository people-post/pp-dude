#include "present/avatar/AvatarCropController.h"
#include "present/AvatarCropOutput.h"
#include "present/ErrorText.h"

#include "common/Logger.h"
#include "common/runtime/AppRuntime.h"
#include "core/error/AppError.h"
#include "platform/ui/SdlAppEvents.h"

#include <algorithm>
#include <cmath>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {
logging::Logger& CropLog() {
  static logging::Logger log = logging::getLogger("Gui.AvatarCrop");
  return log;
}
} // namespace

AvatarCropController::AvatarCropController()
    : page_(AvatarCropActions{
          .cancel = [this]() { Close(); },
          .done = [this]() { Done(); },
          .dismissed = [this]() { EndRequest(); },
      }) {}

AvatarCropController::~AvatarCropController() {
  *alive_ = false;
  SdlAppEvents::SetFingerHandler({});
}

void AvatarCropController::BindShellNavigation(ShellNavigationPorts ports) {
  page_.BindShellNavigation(std::move(ports));
}
void AvatarCropController::BindFlowCoordinator(FlowCoordinatorPorts ports) {
  page_.BindFlowCoordinator(std::move(ports));
}

bool AvatarCropController::RegisterModel(ui::Context* context) {
  return page_.RegisterModel(context);
}

void AvatarCropController::Open(std::shared_ptr<PickedFileLease> file, AvatarCropCommit commit) {
  if (IsOpen()) {
    // One crop page at a time: a second pick that arrives late must not replace the page the user is working on.
    CropLog().warning << "Open ignored: a crop page is already open";
    if (file) {
      file->Release();
    }
    return;
  }
  if (!file || !commit || !page_.CanOpen()) {
    CropLog().warning << "Open ignored: nothing to crop or push_layer is not bound";
    if (file) {
      file->Release();
    }
    return;
  }
  // The request is in place before the page takes the modal slot: a dismissal at once still releases the file.
  file_ = std::move(file);
  commit_ = std::move(commit);
  const unsigned generation = ++generation_;
  if (!page_.Open()) {
    CropLog().warning << "Open ignored: push_layer returned no layer";
    EndRequest();
    return;
  }
  if (!IsOpen()) {
    return; // dismissed while it opened
  }
  SdlAppEvents::SetFingerHandler(
      [this](ui::Context* context, const SDL_Event& event) { return HandleSdlEvent(context, event); });
  const std::string path = file_->path();
  const std::weak_ptr<bool> alive = alive_;
  AppRuntime::PostWorkerNormal([this, alive, generation, path]() {
    Roe<ProfilePhotoPreview> preview = DecodeProfilePhotoPreview(path);
    AppRuntime::PostUI([this, alive, generation, preview = std::move(preview)]() mutable {
      if (alive.expired()) {
        return;
      }
      OnDecoded(generation, std::move(preview));
    });
  });
}

void AvatarCropController::OnDecoded(const unsigned generation, Roe<ProfilePhotoPreview> preview) {
  if (generation != generation_ || !IsOpen()) {
    return;
  }
  if (!preview) {
    CropLog().warning << "Decode failed: " << AppError::Log(preview.error());
    FailWithError(preview.error());
    Close();
    return;
  }
  page_.ShowPicture(preview->full_width, preview->full_height, preview->width, preview->height,
                    std::move(preview->rgba));
}

bool AvatarCropController::HandleSdlEvent(ui::Context* context, const SDL_Event& event) {
  if (!IsOpen() || !context) {
    return false;
  }
  return FeedSurfaceTouch(page_.touch(), event, page_.CurrentTouchSpace(context));
}

void AvatarCropController::Tick() {
  page_.Tick();
}

void AvatarCropController::NotifyFrameEnd() {
  page_.NotifyFrameEnd();
}

void AvatarCropController::Done() {
  const auto& frame = page_.frame();
  if (!frame || !commit_) {
    return;
  }
  ProfileIconCrop crop;
  const int side = std::max(1, static_cast<int>(std::lround(std::min(1024.0, frame->CircleDiameterImagePx()))));
  crop.side = side;
  crop.affine = AvatarCropOutputAffine(*frame, side);
  const unsigned generation = generation_;
  const std::weak_ptr<bool> alive = alive_;
  AvatarCropReply reply;
  reply.uploading = [this, alive, generation](const bool running) {
    if (alive.expired() || generation != generation_ || !IsOpen()) {
      return;
    }
    page_.SetUploading(running);
  };
  reply.finished = [this, alive, generation](const bool ok) {
    if (alive.expired() || generation != generation_ || !IsOpen()) {
      return;
    }
    if (ok) {
      Close();
      return;
    }
    // A refused PIN or a failed upload: the page is as the user left it; they can try again.
    page_.Unlock();
  };
  commit_(crop, std::move(reply));
}

void AvatarCropController::EndRequest() {
  const bool done_in_flight = page_.locked();
  SdlAppEvents::SetFingerHandler({});
  commit_ = nullptr;
  ++generation_; // a decode still running, or a "Done" still answering, is ignored from here on
  if (file_) {
    // Done in flight: the PIN step or the upload worker may be reading the file, and they hold their own references:
    // the page only lets go of its own and the lease releases the file when the last holder is gone. Otherwise the
    // page was the file's holder and it goes now, whichever way the page ended.
    if (AvatarCropButtons::PageMayReleaseFile(done_in_flight)) {
      file_->Release();
    }
    file_.reset();
  }
}

void AvatarCropController::Close() {
  EndRequest();
  page_.Close();
}

void AvatarCropController::Shutdown() {
  Close();
}

} // namespace pp::dude::present
