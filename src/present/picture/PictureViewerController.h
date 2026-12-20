#pragma once

#include "present/AttachmentRead.h"
#include "present/chat/AttachmentOpener.h"
#include "view/FlowCoordinatorPorts.h"
#include "view/picture/PictureViewerPage.h"
#include "view/shell/ShellNavigationPorts.h"

#include <SDL3/SDL_events.h>

#include "present/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::present {

/**
 * The in-app picture viewer (projects/in-app-reader ir3) for what a chat reads (ReaderPagePorts::open_picture): hands
 * the page the decoded pixels and the bar's items, feeds its fingers from SdlAppEvents while it is open, and closes it
 * at the lock (IR008), the pixels with it. UI thread.
 */
class PictureViewerController {
public:
  PictureViewerController() = default;
  ~PictureViewerController();
  PictureViewerController(const PictureViewerController&) = delete;
  PictureViewerController& operator=(const PictureViewerController&) = delete;

  void BindShellNavigation(ShellNavigationPorts ports);
  void BindFlowCoordinator(FlowCoordinatorPorts ports);
  bool RegisterModel(ui::Context* context);

  /** Opens the viewer with `picture` (or replaces the one shown); its note in the user's language when it has none. */
  void Open(ReadPicture picture, PictureViewCallbacks callbacks);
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

  view::PictureViewerPage page_;
  bool fingers_ = false;
};

/** `picture` as the page shows it: `note` is the text said when there are no pixels. */
view::PictureViewerPicture ViewerPictureOf(const ReadPicture& picture, std::string note);

} // namespace pp::dude::present
