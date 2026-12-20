#include "view/shell/ShellHostPorts.h"

#include "view/shell/ShellHost.h"
#include "view/types/Names.h"

namespace pp::dude::view {

ShellCallChromePorts MakeShellCallChromePorts(ShellHost& shell) {
  ShellCallChromePorts ports;
  ports.apply_snapshot = [&shell](const CallChromeSnapshot& snapshot, CallChromeUpdate update) {
    shell.ApplyCallChromeSnapshot(snapshot, update);
  };
  ports.phone_layout = [&shell]() { return shell.State().column_layout == ColumnLayout::Stacked; };
  ports.call_page_height_dp = [&shell]() { return shell.CallPageHeightDp(); };
  ports.close_all_layers = [&shell]() {
    shell.CloseAllLayers();
    // The pushed pages too: on the wide layout one fills the window over the chat about to open.
    shell.PopAllTransients();
  };
  ports.call_picture_on_screen = [&shell]() { return shell.CallPictureOnScreen(); };
  ports.call_visible_peer_streams = [&shell]() { return shell.CallVisiblePeerStreams(); };
  return ports;
}

} // namespace pp::dude::view
