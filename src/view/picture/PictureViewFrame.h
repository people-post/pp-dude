#pragma once

#include "view/types/Names.h"

namespace pp::dude::view {

/**
 * Where the picture viewer draws its picture (no GUI type): fitted to the viewport, zoomed about a point (pinch, wheel,
 * double tap) and panned, never past its edges. Screen convention: dp, x right, y down, positions relative to the
 * viewport's centre. The zoom is relative to the fitted size: 1 shows the whole picture, at most `MaxZoom()`.
 *
 * A finger or a mouse button held on the picture is looser (`held`): a pinch goes below the fit, harder the further it
 * goes, down to kLeastHeldZoom, and at the fit a drag up or down pulls the picture off its place. After the release
 * `PullCloses` says whether the pull went far enough to close the page; otherwise `Settle` brings both back.
 */
class PictureViewFrame {
public:
  /** At least this much zoom is always offered, however small the picture. */
  static constexpr double kMinMaxZoom = 4.0;
  /** A double tap at the fitted size zooms this far, about the tap. */
  static constexpr double kDoubleTapZoom = 2.5;
  /** A held pinch goes no smaller than this (the release springs back to 1). */
  static constexpr double kLeastHeldZoom = 0.5;
  /** A pull this far (dp, up or down) closes the page on release. */
  static constexpr double kPullClosesDp = 96.0;

  struct Rect {
    double x = 0.0; ///< left edge, from the viewport's centre
    double y = 0.0; ///< top edge, from the viewport's centre
    double width = 0.0;
    double height = 0.0;
  };

  /** A picture of `width` x `height` pixels (the drawn copy's; only its shape matters), shown whole. */
  PictureViewFrame(int width, int height);

  /**
   * The viewport's size in dp, and the screen pixels a dp (`px_per_dp`, for the most zoom: two screen pixels to a
   * picture pixel). The zoom and the pan stay, clamped to the new size.
   */
  void SetViewport(double width_dp, double height_dp, double px_per_dp);

  /**
   * Moves the picture by (`dx`, `dy`) dp; it stops at its edges, and an axis it fits along stays centred. `held` (a
   * finger or a button is down) and not zoomed in: up and down pull the picture instead, freely.
   */
  void Pan(double dx, double dy, bool held = false);
  /**
   * Scales by `factor` about `focus` (dp from the viewport's centre): the picture's point there stays there. `held`: it
   * may go below the fit (each step there counts half, so the fingers coming back come back to the same size).
   */
  void ZoomAt(double focus_x, double focus_y, double factor, bool held = false);
  /** Zoomed in: back to the fitted size. At the fitted size: in to kDoubleTapZoom about the tap. */
  void DoubleTap(double focus_x, double focus_y);
  /** Back to the whole picture, centred. */
  void Fit();

  /** Below the fit or pulled: what a hold left that the release takes back. */
  bool Loose() const;
  /** Released here, the pull closes the page (not zoomed in, pulled at least kPullClosesDp). */
  bool PullCloses() const;
  /** How far the picture is pulled (dp, down is positive). */
  double pull() const { return pull_; }
  /** `seconds` of the spring back to the fit and no pull; true while it still moves. */
  bool Settle(double seconds);

  /** The picture on screen. */
  Rect Shown() const;
  double zoom() const { return zoom_; }
  bool Zoomed() const { return zoom_ > 1.0 + 1e-6; }
  double MaxZoom() const;

private:
  /** dp a picture pixel at zoom 1. */
  double FitScale() const;
  void Clamp();

  double width_;
  double height_;
  double viewport_w_ = 0.0;
  double viewport_h_ = 0.0;
  double px_per_dp_ = 1.0;
  double zoom_ = 1.0;
  /** The picture's centre, from the viewport's centre (dp). */
  double offset_x_ = 0.0;
  double offset_y_ = 0.0;
  /** Added to the picture's y: a held drag at the fit. */
  double pull_ = 0.0;
};

} // namespace pp::dude::view
