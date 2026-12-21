#include "present/picture/PictureViewerController.h"

#include "present/touch/SurfaceTouchSdl.h"

#include "common/Logger.h"
#include "platform/ui/SdlAppEvents.h"
#include "view/ViewSystem.h"

#include <memory>
#include <utility>

namespace pp::dude::present {
namespace {

logging::Logger& ViewerLog() {
  static logging::Logger log = logging::getLogger("Gui.PictureViewer");
  return log;
}

} // namespace

view::PictureViewerPicture ViewerPictureOf(const ReadPicture& picture, std::string note) {
  view::PictureViewerPicture out;
  out.title = picture.title;
  if (picture.pixels) {
    out.width = picture.pixels->width;
    out.height = picture.pixels->height;
    out.full_width = picture.pixels->full_width;
    out.full_height = picture.pixels->full_height;
    // The pixels stay where the worker put them: the page shares them, never copies.
    out.rgba = std::shared_ptr<const std::vector<uint8_t>>(picture.pixels, &picture.pixels->rgba);
  } else {
    out.note = std::move(note);
  }
  return out;
}

PictureViewerController::~PictureViewerController() {
  if (fingers_) {
    SdlAppEvents::SetFingerHandler({});
  }
}

void PictureViewerController::BindShellNavigation(ShellNavigationPorts ports) {
  page_.BindShellNavigation(std::move(ports));
}

void PictureViewerController::BindFlowCoordinator(FlowCoordinatorPorts ports) {
  page_.BindFlowCoordinator(std::move(ports));
}

bool PictureViewerController::RegisterModel(ui::Context* context) {
  return page_.RegisterModel(context);
}

void PictureViewerController::BindCovered(std::function<bool()> covered) {
  page_.BindCovered(std::move(covered));
}

void PictureViewerController::BindPhotoPorts(ProfilePhotoPorts ports) {
  photo_ports_ = std::move(ports);
}

void PictureViewerController::Open(ReadPicture picture, PictureViewCallbacks callbacks) {
  ++seq_;
  Show(std::move(picture), std::move(callbacks));
}

void PictureViewerController::OpenPhoto(const std::string& path, std::string title) {
  const uint64_t seq = ++seq_;
  if (path.empty() || !photo_ports_.post_worker || !photo_ports_.post_ui) {
    ViewerLog().warning << "OpenPhoto ignored: " << (path.empty() ? "no path" : "ports are not bound");
    return;
  }
  photo_ports_.post_worker(
      [ports = photo_ports_, path, title = std::move(title), seq, alive = std::weak_ptr<bool>(alive_), this]() mutable {
        ReadPicture picture = ReadProfilePhoto(path, std::move(title), ports);
        ports.post_ui([picture = std::move(picture), seq, alive = std::move(alive), this]() mutable {
          if (alive.expired() || seq != seq_) {
            return; // the viewer was closed, or something else opened, while the photo was read
          }
          Show(std::move(picture), PictureViewCallbacks{});
        });
      });
}

void PictureViewerController::Show(ReadPicture picture, PictureViewCallbacks callbacks) {
  if (!page_.CanOpen()) {
    ViewerLog().warning << "Open ignored: push_layer is not bound";
    return;
  }
  std::string note = picture.pixels ? std::string() : ViewText(picture.note_key);
  view::PictureViewerActions actions;
  actions.open_elsewhere = std::move(callbacks.open_elsewhere);
  if (callbacks.share) {
    actions.share = [share = std::move(callbacks.share)](const ui::Vector2i anchor) { share(anchor.x, anchor.y); };
  }
  actions.dismissed = [this]() { EndView(); };
  if (!page_.Open(ViewerPictureOf(picture, std::move(note)), std::move(actions))) {
    ViewerLog().warning << "Open ignored: push_layer returned no layer";
    return;
  }
  if (!fingers_) {
    fingers_ = true;
    SdlAppEvents::SetFingerHandler(
        [this](ui::Context* context, const SDL_Event& event) { return HandleSdlEvent(context, event); });
  }
}

void PictureViewerController::Close() {
  ++seq_;
  page_.Close();
  EndView();
}

void PictureViewerController::EndView() {
  if (fingers_) {
    fingers_ = false;
    SdlAppEvents::SetFingerHandler({});
  }
}

bool PictureViewerController::HandleSdlEvent(ui::Context* context, const SDL_Event& event) {
  if (!IsOpen() || !context || page_.YieldsFingers()) {
    return false;
  }
  return FeedSurfaceTouch(page_.touch(), event, page_.CurrentTouchSpace(context));
}

void PictureViewerController::Tick() {
  page_.Tick();
}

void PictureViewerController::NotifyFrameEnd() {
  page_.NotifyFrameEnd();
}

} // namespace pp::dude::present
