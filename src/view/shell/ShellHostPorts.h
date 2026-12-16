#pragma once

#include "view/shell/ShellCallChromePorts.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "view/shell/ShellNavigationPorts.h"
#include "view/shell/ShellChromeApplyPorts.h"
#include "view/shell/ShellPinGatePorts.h"
#include "view/shell/ShellSetupPorts.h"

#include <string>
#include "view/types/Names.h"

namespace pp::dude::view {

class ShellHost;

/** Bind global feedback chrome + shared toast/banner/dialog ports from ShellHost. */
ShellFeedbackPorts BindSharedShellFeedback(ShellHost& shell);

/** App composition helper — fills all navigation ports from ShellHost. */
ShellNavigationPorts MakeShellNavigationPorts(ShellHost& shell);

/** The call chrome's ports, filled from ShellHost. */
ShellCallChromePorts MakeShellCallChromePorts(ShellHost& shell);

/** The PIN gate's chrome ports, filled from ShellHost. */
ShellPinGatePorts MakeShellPinGatePorts(ShellHost& shell);

/** The chat's setup ports, filled from ShellHost. */
ShellSetupPorts MakeShellSetupPorts(ShellHost& shell);

/** A surface's chrome-apply ports, filled from ShellHost; `sync_reason` names the surface in the shell's sync log. */
ShellChromeApplyPorts MakeShellChromeApplyPorts(ShellHost& shell, std::string sync_reason);

} // namespace pp::dude::view
