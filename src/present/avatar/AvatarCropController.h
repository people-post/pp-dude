#pragma once

#include "present/avatar/AvatarCropSdlTouch.h"
#include "platform/PickedFileLease.h"
#include "platform/ProfileIconImagePrep.h"
#include "view/FlowCoordinatorPorts.h"
#include "view/avatar/AvatarCropPage.h"
#include "view/shell/ShellNavigationPorts.h"

#include <functional>
#include <memory>
#include "present/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::present {

/** "Done" hands this to the caller; the caller answers `reply.finished(ok)` (true closes the page, false unlocks it)
 *  and tells `reply.uploading(running)` while the upload itself runs (the page shows its "Uploading…" pill then). */
using AvatarCropCommit = std::function<void(ProfileIconCrop crop, AvatarCropReply reply)>;

/**
 * Opens the avatar crop page (AvatarCropPage) over a picked file: decodes it off the UI thread, feeds the page's
 * touch side from SdlAppEvents, and turns "Done" into the crop the caller uploads. It holds the picked file's lease
 * from Open until the page closes. UI thread.
 */
class AvatarCropController {
public:
  AvatarCropController();
  ~AvatarCropController();

  void BindShellNavigation(ShellNavigationPorts ports);
  void BindFlowCoordinator(FlowCoordinatorPorts ports);
  bool RegisterModel(ui::Context* context);

  /** Opens the page over `file` (decoded off the UI thread). `commit` is called by "Done". */
  void Open(std::shared_ptr<PickedFileLease> file, AvatarCropCommit commit);
  /** Closes the page and releases the file. */
  void Close();
  bool IsOpen() const { return page_.IsOpen(); }
  /** Once per frame, before Context::Update: layout changes, summed finger movement, the view for the element. */
  void Tick();
  /** After Context::Update: keep the frame loop turning while the page is open. */
  void NotifyFrameEnd();
  void Shutdown();

  /** SdlAppEvents' finger handler while the page is open; true = taken. */
  bool HandleSdlEvent(ui::Context* context, const SDL_Event& event);

private:
  void OnDecoded(unsigned generation, Roe<ProfilePhotoPreview> preview);
  void Done();
  /** The page is going (closed or dismissed): the request's file and callbacks go with it. */
  void EndRequest();

  unsigned generation_ = 0;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::shared_ptr<PickedFileLease> file_;
  AvatarCropCommit commit_;
  AvatarCropPage page_;
};

} // namespace pp::dude::present
