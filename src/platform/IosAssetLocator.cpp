#include "platform/IosAssetLocator.h"

#include "core/product/IPathProvider.h"

#include <filesystem>
#include "platform/types/Names.h"

namespace pp::dude::platform {

std::string IosAssetLocator::Resolve(const std::string& relative) const {
  return (std::filesystem::path(IPathProvider::Instance().BundleAssetsDir()) / relative).lexically_normal().string();
}

} // namespace pp::dude::platform
