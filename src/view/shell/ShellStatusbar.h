#pragma once

#include "view/shell/StatusbarSnapshots.h"
#include "view/ShellTypes.h"

#include <functional>
#include "view/types/Names.h"

namespace ui {
class Context;
class DataModelConstructor;
} // namespace ui

namespace pp::dude::view {

/**
 * The desktop status bar: the relay / direct / inbound cluster and the load chips, and the popover
 * that details them (reachability, UPnP, network and relay rates), with Retest and Network settings.
 * Its fields are the window model's (ShellState statusbar_*); ShellHost owns it.
 *
 * UI thread.
 */
class ShellStatusbar {
public:
  ShellStatusbar(ShellState& state, ui::Context*& context, const StatusbarPorts& ports,
                 std::function<void()> apply_safe_area_layout);

  void Bind(ui::DataModelConstructor& ctor);
  void Dirty();
  void RefreshVisibility();
  void OpenPopover();
  void ClosePopover();
  void TogglePopover();
  void RefreshCluster();
  /** The popover offers "Open network settings" only while Advanced settings are shown. */
  void SetAdvanced(bool advanced);

private:
  void DirtyPopover();
  void ClearCluster();
  bool ApplyCluster(const StatusbarClusterSnapshot& snap);
  void ClearPopover();
  bool ApplyPopover(const StatusbarPopoverSnapshot& snap);
  void RefreshPopover();
  void PositionPopover();
  void RetestReachability();
  void OpenNetworkSettings();

  ShellState& state_;
  ui::Context*& context_;
  const StatusbarPorts& ports_;
  std::function<void()> apply_safe_area_layout_;
  bool popover_needs_position_ = false;
};

} // namespace pp::dude::view
