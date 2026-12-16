#pragma once

#include "view/FlowCoordinatorPorts.h"
#include "view/shell/ShellNavigationPorts.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <ui/base/ObserverPtr.h>
#include <ui/base/Types.h>
#include <ui/dom/Element.h>
#include "view/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::view {

/** What the scan page lets the user do; the scan's owner implements it. */
struct ScanActions {
  std::function<void()> cancel;
  /** "Try again" after a failed start. */
  std::function<void()> retry;
  /** "My QR code" under the frame (shown while SetCanShowMyQr is on). */
  std::function<void()> show_my_qr;
  /** The page went on its own (back, Escape, a newer modal): not called after Close. */
  std::function<void()> dismissed;
};

/**
 * The full-screen scan page: the "qr_scan" data model, its layer and modal slot, and the camera preview element. It
 * shows what its owner tells it and reports the user's taps through ScanActions; it knows nothing of the camera.
 */
class ScanPage {
public:
  explicit ScanPage(ScanActions actions);

  void BindShellNavigation(ShellNavigationPorts ports);
  void BindFlowCoordinator(FlowCoordinatorPorts ports);
  bool RegisterModel(ui::Context* context);
  bool Registered() const { return context_ != nullptr; }

  /** A layer can be pushed (the shell is bound). */
  bool CanOpen() const { return static_cast<bool>(navigation_.push_layer); }
  /** Pushes the page and takes the modal slot; false when the shell gave no layer. */
  bool Open();
  /** Closes the page and drops the late hint; ScanActions::dismissed is not called. */
  void Close();
  bool IsOpen() const { return layer_id_ >= 0; }

  /** The line under the viewfinder, and whether it reads as a failure (with "Try again"). */
  void ShowStatus(const std::string& text, bool failed);
  /** The same line, the failure flag as it is. */
  void ShowStatusText(const std::string& text);
  void SetCanShowMyQr(bool can);
  /** One more line with an action under it, until the page closes. Nothing happens while the page is closed. */
  void ShowLateHint(const std::string& text, const std::string& action_label, std::function<void()> on_action);
  /** A line the owner keeps across openings ("" clears it). */
  void SetDigitsLine(const std::string& text);
  /** A camera frame for the preview (RGBA), drawn mirrored when asked. */
  void ShowFrame(int width, int height, std::vector<uint8_t> rgba, bool mirrored);
  /** After Context::Update: keep the preview moving while the page is open. */
  void RequestNextFrame();

private:
  void OnDismissed();
  void ClearLateHint();
  void FindPreview();
  void DirtyStatus();

  ScanActions actions_;
  ShellNavigationPorts navigation_;
  FlowCoordinatorPorts flow_;
  ui::Context* context_ = nullptr;
  ui::ObserverPtr<ui::Element> preview_;
  int layer_id_ = -1;
  ui::String status_;
  bool failed_ = false;
  bool can_show_my_qr_ = false;
  ui::String digits_line_;
  ui::String late_hint_;
  ui::String late_action_;
  std::function<void()> on_late_action_;
};

} // namespace pp::dude::view
