#pragma once

#include "core/product/IPathProvider.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

// Selected at runtime on iPhone/iPad (TARGET_OS_IPHONE).
class IosPathProvider : public IPathProvider {
public:
  std::string ConfigDir() const override;
  std::string DataDir(const std::string& override_path) const override;
  std::string CacheDir(const std::string& data_dir) const override;
  std::string BundleAssetsDir() const override;
};

} // namespace pp::dude::platform
