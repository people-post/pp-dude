#pragma once

#include "view/FlowCoordinatorPorts.h"
#include "view/avatar/AvatarCropFrame.h"
#include "view/avatar/AvatarCropTouch.h"
#include "view/shell/ShellNavigationPorts.h"

#include <ui/base/ObserverPtr.h>
#include <ui/dom/Element.h>
#include <ui/dom/EventListener.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::view {

/** The crop page's viewport circle: min(width - 48, height - 48, 320) dp, at least 1. */
double AvatarCropViewportDiameter(double element_w_dp, double element_h_dp);

/** What a mouse wheel notch does: zoom factor for `wheel_delta_y` (positive = down = out), clamped per event. */
double AvatarCropWheelFactor(double wheel_delta_y);

/**
 * The page's state, as a pure decision for "Done" and the buttons: a photo must be on screen and nothing in flight.
 * Done while locked (a double tap) or while loading does nothing.
 */
struct AvatarCropButtons {
  static bool CanDone(bool loading, bool locked, bool has_frame) { return !loading && !locked && has_frame; }
  static bool CanRotate(bool loading, bool locked, bool has_frame) { return CanDone(loading, locked, has_frame); }
  static bool CanCancel(bool locked) { return !locked; }
  /** The page may release the picked file itself only while no "Done" is in flight; after that the PIN step and the
   *  upload hold the file, and the lease releases it when the last of them lets go. */
  static bool PageMayReleaseFile(bool locked) { return !locked; }
};

/** What the crop page lets the user do; the page's owner implements it. */
struct AvatarCropActions {
  /** "Cancel" (never while "Done" is in flight). */
  std::function<void()> cancel;
  /** "Done": the page has locked itself and applied the last movement; read frame() now. */
  std::function<void()> done;
  /** The shell closed the page itself (back key, swipe, a layer sweep). Called before the page resets, so locked()
   *  still tells whether "Done" was in flight. Not called after Close. */
  std::function<void()> dismissed;
};

/**
 * The avatar crop page (PLAN-avatar-edit items 9 and 11): a full-screen page with the picture under a fixed round
 * viewport. Fingers come from its owner (OnFinger, ahead of the UI library); the mouse (drag, wheel) through DOM
 * events on the crop element. It knows nothing of files or uploads. UI thread.
 */
class AvatarCropPage : public ui::EventListener {
public:
  explicit AvatarCropPage(AvatarCropActions actions);
  ~AvatarCropPage() override;

  void BindShellNavigation(ShellNavigationPorts ports);
  void BindFlowCoordinator(FlowCoordinatorPorts ports);
  bool RegisterModel(ui::Context* context);

  /** A layer can be pushed (the shell is bound). */
  bool CanOpen() const { return static_cast<bool>(navigation_.push_layer); }
  /** Pushes the page, loading, and takes the modal slot; false when the shell gave no layer. */
  bool Open();
  /** Closes the page and forgets the picture; AvatarCropActions::dismissed is not called. */
  void Close();
  bool IsOpen() const { return layer_id_ >= 0; }

  /** The decoded, upright picture: `full_*` is the original's size, `width` x `height` the RGBA preview's. */
  void ShowPicture(int full_width, int full_height, int width, int height, std::vector<uint8_t> rgba);
  /** "Done" is answered: the page unlocks (a refused PIN, a failed upload) and the user can try again. */
  void Unlock();
  /** The upload itself runs (the "Uploading…" pill). */
  void SetUploading(bool running);
  bool locked() const { return locked_; }
  /** The framing the user sees (empty until the picture is decoded). */
  const std::optional<AvatarCropFrame>& frame() const { return frame_; }

  /** Where the crop element is, for the touch side (`context` is the one the finger event came to). */
  CropTouchSpace TouchSpace(ui::Context* context);
  AvatarCropTouch& touch() { return touch_; }

  /** Once per frame, before Context::Update: layout changes, summed finger movement, the view for the element. */
  void Tick();
  /** After Context::Update: keep the frame loop turning while the page moves. */
  void NotifyFrameEnd();

  void ProcessEvent(ui::Event& event) override;

private:
  void OnDismissed();
  void Reset();
  void Dirty();
  void SyncPaused();
  void DeliverPicture();
  ui::Element* FindSurface();
  void PushView();
  void Done();
  void Rotate();
  void EndMouseDrag();

  struct Picture {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;
  };

  AvatarCropActions actions_;
  ShellNavigationPorts navigation_;
  FlowCoordinatorPorts flow_;
  ui::Context* context_ = nullptr;
  int layer_id_ = -1;

  std::optional<AvatarCropFrame> frame_;
  /** The decoded picture, until the crop element exists and takes it. */
  std::optional<Picture> pending_picture_;
  AvatarCropTouch touch_;
  ui::ObserverPtr<ui::Element> surface_;
  ui::ObserverPtr<ui::Element> drag_doc_;
  bool listening_ = false;
  bool dragging_ = false;
  float drag_x_ = 0.0f;
  float drag_y_ = 0.0f;
  bool view_dirty_ = false;
  bool loading_ = false;
  bool locked_ = false;
  bool uploading_ = false;
};

} // namespace pp::dude::view
