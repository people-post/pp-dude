#pragma once

#include "gui/shell/ShellCallChromePorts.h"
#include "gui/shell/ShellFeedbackPorts.h"
#include "gui/shell/ShellNavigationPorts.h"

namespace pbr {

class ShellHost;

/** Bind global feedback chrome + shared toast/banner/dialog ports from ShellHost. */
ShellFeedbackPorts BindSharedShellFeedback(ShellHost& shell);

/** App composition helper — fills all navigation ports from ShellHost. */
ShellNavigationPorts MakeShellNavigationPorts(ShellHost& shell);

/** The call chrome's ports, filled from ShellHost. */
ShellCallChromePorts MakeShellCallChromePorts(ShellHost& shell);

} // namespace pbr
