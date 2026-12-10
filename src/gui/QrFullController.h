#pragma once

#include "gui/FlowCoordinatorPorts.h"
#include "gui/shell/ShellNavigationPorts.h"

#include <ui/base/Types.h>

#include <functional>
#include <string>

namespace ui {
class Context;
}

namespace pbr {

/**
 * A link code (the new device's offer, the main device's reply) shown large: a full-screen white layer with the whole
 * picture (quiet zone included) as wide as the screen's short side and only its 4 digits under it. A tap anywhere, the back
 * key or an edge swipe closes it (the flow coordinator's cancel). The host that opened it also closes it, explicitly, on
 * a lock, a sign-out, an expiry and when its page closes. The screen's brightness is not touched. UI thread.
 */
class QrFullController {
public:
  void BindShellNavigation(ShellNavigationPorts ports);
  void BindFlowCoordinator(FlowCoordinatorPorts ports);
  bool RegisterModel(ui::Context* context);

  /**
   * Opens the layer over `qr_svg` (QrSvgContentBinary's content) with `digits` under it. `on_closed` runs when the person
   * closes it, not after Close(). Empty content or an open layer does nothing.
   */
  void Open(const std::string& qr_svg, const std::string& digits, std::function<void()> on_closed = {});
  /** The host closes it (no `on_closed`). */
  void Close();
  bool IsOpen() const { return layer_id_ >= 0; }
  void Shutdown() { Close(); }

  /** The side the code is drawn at on a screen of this size, in dp: the short side (the whole picture, quiet zone included). */
  static int SideFor(float width_dp, float height_dp);

private:
  /** The person closed it (tap): the layer is closed, then the host is told. */
  void CloseByPerson();
  /** The layer is gone (tap, back or swipe): the code is dropped and the host told. */
  void CloseByPersonDone();

  ShellNavigationPorts navigation_;
  FlowCoordinatorPorts flow_;
  ui::Context* context_ = nullptr;
  int layer_id_ = -1;
  ui::String svg_;
  ui::String code_;
  ui::String side_;
  std::function<void()> on_closed_;
};

} // namespace pbr
