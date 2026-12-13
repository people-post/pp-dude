#pragma once

#include <string>

namespace pbr {

/** Keep the current developer log and its five previous launches; unrelated files are untouched. */
void PruneDebugLogHistory(const std::string& log_path);

} // namespace pbr
