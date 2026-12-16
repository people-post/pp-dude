#pragma once

#include "view/ViewSystem.h"

#include <string>

namespace pp::dude::view {

/** The working-set panel's body when the answer's set cannot be shown again (its snapshot is gone). */
inline std::string WorkingSetUnavailableRml() {
  return "<p class=\"muted\">" + ViewText("working_set.unavailable_body") + "</p>";
}

} // namespace pp::dude::view
