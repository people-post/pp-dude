#include "app/DebugLogHistory.h"

#include "core/diagnostics/LogFile.h"

#include <filesystem>

namespace pbr {

void PruneDebugLogHistory(const std::string& log_path) {
  if (log_path.empty()) {
    return;
  }
  constexpr std::size_t kPreviousLaunches = 5;
  for (const auto& file : pp::core::LogFile::FamilyFiles(log_path)) {
    if (file.current) {
      continue;
    }
    bool keep = false;
    for (std::size_t i = 1; i <= kPreviousLaunches; ++i) {
      keep = keep || file.name == pp::core::LogFile::RotatedPath(log_path, i);
    }
    if (!keep) {
      std::error_code ec;
      std::filesystem::remove(file.name, ec);
    }
  }
}

} // namespace pbr
