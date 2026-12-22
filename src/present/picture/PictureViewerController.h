#pragma once

#include "present/AttachmentRead.h"
#include "present/chat/AttachmentOpener.h"
#include "present/picture/ProfilePhoto.h"
#include "view/FlowCoordinatorPorts.h"
#include "view/picture/PictureViewerPage.h"
#include "view/shell/ShellNavigationPorts.h"

#include <SDL3/SDL_events.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "present/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::present {

/**
 * The in-app picture viewer (projects/in-app-reader ir3) for what a chat reads (ReaderPagePorts::open_picture) and for
 * profile photos (OpenPhoto): hands the page the decoded pixels and the bar's items, feeds its fingers from SdlAppEvents
 * while it is open, and closes it at the lock (IR008), the pixels with it. UI thread.
 */
class PictureViewerController {
public:
  PictureViewerController() = default;
  ~PictureViewerController();
  PictureViewerController(const PictureViewerController&) = delete;
  PictureViewerController& operator=(const PictureViewerController&) = delete;

  void BindShellNavigation(ShellNavigationPorts ports);
  void BindFlowCoordinator(FlowCoordinatorPorts ports);
  /** True while the shell's dialog is open: the viewer leaves the fingers to it ("Open in another app" asks in one). */
  void BindCovered(std::function<bool()> covered);
  bool RegisterModel(ui::Context* context);
  /** Where OpenPhoto reads and decodes. */
  void BindPhotoPorts(ProfilePhotoPorts ports);

  /** Opens the viewer with `picture` (or replaces the one shown); its note in the user's language when it has none. */
  void Open(ReadPicture picture, PictureViewCallbacks callbacks);
  /**
   * Opens the viewer with the profile photo at `path` (a stored icon), titled `title` (the person's name, or empty),
   * once the worker has read it; no bar items. A Close, or another Open, before then wins: the photo is not shown.
   */
  void OpenPhoto(const std::string& path, std::string title);
  /** Closes it, the pixels with it (the lock, a sign-out, a profile switch). */
  void Close();
  bool IsOpen() const { return page_.IsOpen(); }
  /** Once per frame, before Context::Update. */
  void Tick();
  /** After Context::Update. */
  void NotifyFrameEnd();

  /** SdlAppEvents' finger handler while the viewer is open; true = taken. */
  bool HandleSdlEvent(ui::Context* context, const SDL_Event& event);

private:
  /** The page is going (closed or dismissed by the user): fingers go back to the UI library. */
  void EndView();

  /** The view's Open, after `seq_` moved on (OpenPhoto's answer checks it). */
  void Show(ReadPicture picture, PictureViewCallbacks callbacks);

  view::PictureViewerPage page_;
  bool fingers_ = false;
  ProfilePhotoPorts photo_ports_;
  /** Bumped by every Open, OpenPhoto and Close: a photo read before it is not shown. */
  uint64_t seq_ = 0;
  /** Gone with the controller: a photo answered after it does nothing. */
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

/** `picture` as the page shows it: `note` is the text said when there are no pixels. */
view::PictureViewerPicture ViewerPictureOf(const ReadPicture& picture, std::string note);

} // namespace pp::dude::present
