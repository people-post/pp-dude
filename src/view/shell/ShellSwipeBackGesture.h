#pragma once

#include "view/ListenerRegistrations.h"
#include "view/ShellGestureAxis.h"
#include "view/shell/Slide.h"

#include <ui/dom/Element.h>
#include <ui/dom/EventListener.h>
#include <ui/base/Types.h>

#include <chrono>
#include <functional>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class Context;
class Event;
class ElementDocument;
} // namespace ui

namespace pp::dude::view {

/** Horizontal edge / chrome swipe-back for drill-down surfaces. */
class ShellSwipeBackGesture : public ui::EventListener {
public:
  using DismissCallback = std::function<void()>;

  /** The edge strip a swipe back starts in (require_edge), from the listen surface's left edge. */
  static constexpr float kEdgeSwipeWidthDp = 28.f;

  struct AttachOptions {
    float width_dp_fallback = 0.f;
    /** Class names that count as chrome (back starts from anywhere on these). */
    std::vector<std::string> chrome_classes = {"shell-back-btn"};
    const char* dragging_class = "shell-swipe-dragging";
    ShellGestureAxisLock* axis_lock = nullptr;
    bool require_edge = true;
    /**
     * Element that slides horizontally. Defaults to the listen surface when null.
     * Use when the listener is on a parent (e.g. settings pane) but only the detail
     * panel should translate.
     */
    ui::Element* transform_target = nullptr;
    /**
     * Optional: the page the sliding one covers. It follows the slide (Slide::Push): back in from the left and
     * lighter as the finger uncovers it, and either way with the release.
     */
    ui::Element* under = nullptr;
    /** Optional: more that moves with the slide (the stack bar's chevron, ShellHost::StackBarTracks). */
    std::vector<Slide::Track> also;
    /**
     * Optional: only start when the event target is under this element (or chrome).
     * Useful when listening on a parent that also hosts non-drill-down chrome.
     */
    ui::Element* content_root = nullptr;
    /**
     * Optional: a press this says true for never starts the swipe-back. A list row's own swipe that is open claims the
     * drags that start on it (the New chat contact rows), so the page must not slide at the same time.
     */
    std::function<bool(ui::Element* target)> ignore_press;
    /**
     * A press that starts in the left edge strip may begin the swipe even on a button. Settings pages are made of
     * buttons (cards, rows, choices), and a button anywhere else still keeps its press: only the edge strip is ours.
     */
    bool edge_over_buttons = false;
  };

  void Attach(ui::Element* listen_surface, ui::Context* context, AttachOptions options, DismissCallback on_dismiss);
  void Detach();
  void Abort();
  /** A finger is on it (pressed, or dragging the page). */
  bool Held() const { return tracking_ || dragging_; }

  void ProcessEvent(ui::Event& event) override;

private:
  bool ShouldIgnoreTarget(ui::Element* target, int x_px) const;
  bool ShouldStartSwipe(ui::Element* target, int x_px) const;
  bool IsChromeRegion(ui::Element* target) const;
  bool IsUnder(ui::Element* ancestor, ui::Element* target) const;
  ui::Element* TransformTarget() const;
  void BeginDrag(int x_px, int y_px, bool from_edge);
  void UpdateDrag(int x_px, int y_px, ui::Event& event);
  void EndDrag();
  /** Gives back what this press took from the shared axis lock (see UpdateDrag's Vertical branch). */
  void ReleaseAxisLock();
  /** Moves the surface to `dx_dp` from where it is (Slide::Push: held under a finger, else sliding), and the page
   *  under it along (`options_.under`). */
  void SetSurfaceOffset(float dx_dp, bool animate);
  void SetDocumentDragCapture(bool enabled);
  float PixelDeltaToDp(int delta_px) const;
  float ResolveSurfaceWidthDp() const;

  ui::Element* surface_ = nullptr;
  ui::Element* transform_target_ = nullptr;
  ui::Element* content_root_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
  ui::Context* context_ = nullptr;
  AttachOptions options_;
  DismissCallback on_dismiss_;
  bool attached_ = false;
  bool document_drag_capture_ = false;
  bool tracking_ = false;
  bool dragging_ = false;
  bool from_edge_ = false;
  /** This press moved the shared lock off None / set its prefer-horizontal flag; it releases them when it ends. */
  bool owns_axis_lock_ = false;
  bool armed_prefer_horizontal_ = false;
  /** Set when a drag ended on this surface: the click that follows the release is dropped. */
  bool swallow_click_ = false;
  std::chrono::steady_clock::time_point swallow_click_since_{};
  int drag_start_x_px_ = 0;
  int drag_start_y_px_ = 0;
  int drag_last_x_px_ = 0;
  int drag_last_y_px_ = 0;
  /** Where the surface is, in dp from home: a release slides from here. */
  float offset_dp_ = 0.f;

  /** Last member: goes first, while the rest is whole. Takes off the listeners whose element is still there. */
  ListenerRegistrations listeners_{*this};
};

} // namespace pp::dude::view
