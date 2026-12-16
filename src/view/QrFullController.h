#pragma once

#include "view/FlowCoordinatorPorts.h"
#include "view/shell/ShellNavigationPorts.h"

#include <ui/base/Types.h>

#include <functional>
#include <string>
#include "view/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::view {

/**
 * A link code (the new device's offer, the main device's reply) shown large: a full-screen white layer with the whole
 * picture (quiet zone included) as wide as the screen's short side and only its 4 digits under it. A tap anywhere, the back
 * key or an edge swipe closes it (the flow coordinator's cancel). The host that opened it also closes it, explicitly, on
 * a lock, a sign-out, an expiry and when its page closes. The screen's brightness is not touched. UI thread.
 *
 * It opens only in the compact layout held upright (a phone in portrait): in a framed panel (a desktop window, a wide
 * iPad) or sideways the square code would not fit the layer, so a tap on the code does nothing there. It never covers a
 * call: it does not open while a ring or a call screen is up, and it closes (telling its opener) when one comes up.
 * One instance serves two openers (the gate, Settings); each closes only its own layer.
 */
class QrFullController {
public:
  /** Who opened the layer. */
  enum class Owner { None, Gate, Settings };

  void BindShellNavigation(ShellNavigationPorts ports);
  void BindFlowCoordinator(FlowCoordinatorPorts ports);
  bool RegisterModel(ui::Context* context);

  /**
   * Opens the layer over `qr_svg` (QrSvgContentBinary's content) with `digits` under it, for `owner`. `on_closed` runs
   * when the layer goes by any way but the opener's own Close(owner): the person closes it, a call comes up, the window
   * turns. Returns whether it opened: false for empty content, an open layer, a layout it does not fit, a call on screen.
   */
  bool Open(const std::string& qr_svg, const std::string& digits, std::function<void()> on_closed = {},
            Owner owner = Owner::None);
  /** The opener closes its own layer (no `on_closed`); another opener's layer stays. */
  void Close(Owner owner);
  /** The host closes it whoever opened it (no `on_closed`): a profile reset, shutdown. */
  void Close();
  /** A call came up, the layout changed: closes it and tells the opener (`on_closed`). */
  void CloseAndNotify();
  /** After the shell's layout was synced: a layer that no longer fits closes (CloseAndNotify). */
  void OnShellLayoutSynced();
  bool IsOpen() const { return layer_id_ >= 0; }
  void Shutdown() { Close(); }

  /** The layer fits here: compact layout, upright, no call on screen. */
  bool FitsHere() const;

  /** The side the code is drawn at on a screen of this size, in dp: the width (the whole picture, quiet zone included), less if the digits would not fit under it. */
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
  Owner owner_ = Owner::None;
  ui::String svg_;
  ui::String code_;
  ui::String side_;
  std::function<void()> on_closed_;
};

} // namespace pp::dude::view
