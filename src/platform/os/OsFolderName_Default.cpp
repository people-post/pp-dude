#include "platform/os/OsFolderName.h"

#include "core/base/PathUtf8.h"
#include "platform/types/Names.h"

namespace pp::dude::platform::os {

// No localized folder names here: the folder's own name.
std::string FolderDisplayName(const std::string& path) {
  const std::filesystem::path folder = PathFromUtf8(path);
  const std::filesystem::path name = folder.filename().empty() ? folder.parent_path().filename() : folder.filename();
  return name.empty() ? path : PathToUtf8(name);
}

} // namespace pp::dude::platform::os
