#include "view/shell/ShellHostPorts.h"

#include "view/shell/ShellHost.h"

#include <ui/base/SystemInterface.h>
#include "view/types/Names.h"

namespace pp::dude::view {

ShellPinGatePorts MakeShellPinGatePorts(ShellHost& shell) {
  ShellPinGatePorts ports;
  ports.apply_pin_gate = [&shell](const PinGateState& state) { shell.ApplyPinGateState(state); };
  ports.pin_gate_snapshot = [&shell]() { return shell.State().pin_gate; };
  ports.set_unlock_in_progress = [&shell](const bool in_progress) {
    shell.State().unlock_in_progress = in_progress;
    shell.ReconcileStartupCover();
  };
  ports.set_activity = [&shell](const bool visible, const ui::String& message) { shell.SetActivity(visible, message); };
  ports.dirty_pin_gate = [&shell]() { shell.DirtyPinGate(); };
  ports.remount_pin_gate = [&shell]() { shell.RemountPinGateChrome(); };
  ports.settle_startup_cover = [&shell]() { shell.SettleStartupCoverArm(); };
  ports.show_toast = [&shell](const std::string& message) { shell.ShowPinGateToast(message); };
  ports.clear_clipboard_if_equals = [](const std::string& text) {
    ui::SystemInterface* system = ui::GetSystemInterface();
    if (system == nullptr || text.empty()) {
      return;
    }
    ui::String now;
    system->GetClipboardText(now);
    if (std::string(now.c_str(), now.size()) == text) {
      system->SetClipboardText("");
    }
  };
  return ports;
}

} // namespace pp::dude::view
