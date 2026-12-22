#pragma once

#include "view/FlowCoordinatorPorts.h"
#include "view/picture/PictureViewFrame.h"
#include "view/shell/ShellNavigationPorts.h"
#include "view/touch/SurfaceTouch.h"

#include <ui/base/ObserverPtr.h>
#include <ui/base/Types.h>
#include <ui/dom/Element.h>
#include <ui/dom/EventListener.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::view {

/** A picture to view: the decoded copy to draw, or, when there is none, a note saying why. */
struct PictureViewerPicture {
  /** The bar's title (the file's name). */
  std::string title;
  /** The drawn copy's size: premultiplied RGBA, `width` x `height`, its long side at most 4096 px. */
  int width = 0;
  int height = 0;
  /** The original's size (the copy may be smaller). */
  int full_width = 0;
  int full_height = 0;
  /** Null (or the wrong size) when the picture could not be shown; `note` says why. Shared, never copied. */
  std::shared_ptr<const std::vector<uint8_t>> rgba;
  /** Shown instead of the picture when there are no pixels, in the user's language. */
  std::string note;
};

/** What the viewer offers besides closing; the page's owner implements it. An empty action hides its button. */
struct PictureViewerActions {
  /** "Open in another app". */
  std::function<void()> open_elsewhere;
  /** "Share": `anchor` is the Share button's centre in the context's pixels (where a share sheet points from). */
  std::function<void(ui::Vector2i anchor)> share;
  /** The user closed the page (its close button, the back key, a swipe, a layer sweep). Not called after Close() or
   *  when a second Open replaces the picture. */
  std::function<void()> dismissed;
};

/**
 * The picture viewer page (projects/in-app-reader ir3): a full-screen dark page, the picture fitted in it, zoomed by a
 * pinch, the wheel or a double tap and panned when zoomed. A pinch below the fit and a drag up or down at the fit
 * spring back on release; a one-finger drag far enough closes the page, like the close button, the back key and the
 * edge swipe (the touch side leaves the left edge strip to the shell). The bar has the close button, the title, "Open
 * in another app" and Share. Fingers come from its owner (touch(), ahead of the UI library); the mouse (drag, wheel,
 * double click) through DOM events on the picture's element. It knows nothing of files. UI thread.
 */
class PictureViewerPage : public ui::EventListener {
public:
  PictureViewerPage();
  ~PictureViewerPage() override;

  void BindShellNavigation(ShellNavigationPorts ports);
  void BindFlowCoordinator(FlowCoordinatorPorts ports);
  /** True while the shell draws something over the page that its fingers belong to (its dialog). */
  void BindCovered(std::function<bool()> covered) { covered_ = std::move(covered); }
  bool RegisterModel(ui::Context* context);

  /** A layer can be pushed (the shell is bound). */
  bool CanOpen() const { return static_cast<bool>(navigation_.push_layer); }
  /**
   * Pushes the page with `picture` and takes the modal slot; false when the shell gave no layer. While open, a second
   * Open replaces the picture and the actions in place (the first's `dismissed` is not called).
   */
  bool Open(PictureViewerPicture picture, PictureViewerActions actions);
  /** Closes the page and drops the picture (the texture goes with the element); `dismissed` is not called. */
  void Close();
  bool IsOpen() const { return layer_id_ >= 0; }

  /** Where the picture is shown (empty with no picture). */
  const std::optional<PictureViewFrame>& frame() const { return frame_; }

  /** Where the picture's element is, for the touch side (`context` is the one the finger event came to). */
  TouchSpace CurrentTouchSpace(ui::Context* context);
  SurfaceTouch& touch() { return touch_; }
  /**
   * Whether a finger now belongs to what covers the page (BindCovered), not to the picture: then the page forgets the
   * fingers it was following, and its owner hands the event to the UI library, so the dialog's buttons answer.
   */
  bool YieldsFingers();

  /** Once per frame, before Context::Update: layout changes, summed finger movement, double taps, the element's view. */
  void Tick();
  /** After Context::Update: keep the frame loop turning while the picture moves. */
  void NotifyFrameEnd();

  void ProcessEvent(ui::Event& event) override;

private:
  /** The close button: the page closes its layer, then tells the owner. */
  void UserClosed();
  /** The shell closed the layer (the modal's cancel): the page forgets itself, then tells the owner. */
  void OnDismissed();
  void Reset();
  void Dirty();
  void SyncPaused();
  void TakePicture(PictureViewerPicture picture);
  void DeliverPicture();
  ui::Element* FindSurface();
  /** The viewport from the element's box; false when it has none yet. */
  bool SyncViewport();
  void PushView();
  void EndMouseDrag();
  /** (`x`, `y`) in context pixels as dp from the element's centre. */
  bool FromSurface(float x, float y, double& x_dp, double& y_dp);
  void Share(ui::Event& event);

  PictureViewerActions actions_;
  ShellNavigationPorts navigation_;
  FlowCoordinatorPorts flow_;
  std::function<bool()> covered_;
  ui::Context* context_ = nullptr;
  int layer_id_ = -1;

  std::optional<PictureViewFrame> frame_;
  int width_ = 0;
  int height_ = 0;
  std::shared_ptr<const std::vector<uint8_t>> rgba_;
  /** The element does not have the picture yet (it is made with the layer, after Open). */
  bool pending_ = false;
  SurfaceTouch touch_;
  ui::ObserverPtr<ui::Element> surface_;
  ui::ObserverPtr<ui::Element> drag_doc_;
  bool listening_ = false;
  bool dragging_ = false;
  float drag_x_ = 0.0f;
  float drag_y_ = 0.0f;
  bool view_dirty_ = false;
  /** A finger or the mouse button was on the picture at the last Tick (its release may close the page). */
  bool held_ = false;
  /** This hold had two fingers pinching: its pull springs back, never closes (a pinch drifts). */
  bool pinched_ = false;
  std::chrono::steady_clock::time_point last_tick_{};

  // The data model.
  ui::String title_;
  ui::String note_;
  bool has_picture_ = false;
  bool can_open_ = false;
  bool can_share_ = false;
};

} // namespace pp::dude::view
