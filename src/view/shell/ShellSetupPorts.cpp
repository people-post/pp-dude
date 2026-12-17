#include "view/shell/ShellHostPorts.h"

#include "view/shell/ShellHost.h"
#include "view/types/Names.h"

namespace pp::dude::view {

ShellSetupPorts MakeShellSetupPorts(ShellHost& shell) {
  ShellSetupPorts ports;
  ports.initialize = [&shell](ui::Context* context) { shell.Initialize(context); };
  ports.set_fonts_ready = [&shell](const bool ready) { shell.State().fonts_ready = ready; };
  ports.fonts_ready = [&shell]() { return shell.State().fonts_ready; };
  ports.register_pane = [&shell](const PaneSpec& spec) { shell.RegisterPane(spec); };
  ports.update = [&shell](ui::Context* context) { shell.Update(context); };
  ports.sync_layout = [&shell]() { shell.SyncLayout(); };
  return ports;
}

} // namespace pp::dude::view
