#pragma once

#include "view/shell/ShellCallChromePorts.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "view/shell/ShellNavigationPorts.h"

namespace pbr {

class ShellHost;

/** Bind global feedback chrome + shared toast/banner/dialog ports from ShellHost. */
ShellFeedbackPorts BindSharedShellFeedback(ShellHost& shell);

/** App composition helper — fills all navigation ports from ShellHost. */
ShellNavigationPorts MakeShellNavigationPorts(ShellHost& shell);

/** The call chrome's ports, filled from ShellHost. */
ShellCallChromePorts MakeShellCallChromePorts(ShellHost& shell);

} // namespace pbr
