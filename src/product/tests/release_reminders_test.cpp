// What the app's release version decides: the version constants themselves (AppVersion.h, the product's). A reminder
// that fails on purpose once a version is reached goes here too.
#include "core/product/AppVersion.h"

#include <gtest/gtest.h>

#include <string>
#include "product/types/Names.h"

namespace pp::dude::product {
namespace {

TEST(AppVersion, ConstantsPresent) {
  EXPECT_FALSE(std::string(AppVersionString()).empty());
  EXPECT_GE(kProtocolGen, 1);
  EXPECT_GE(kMinPeerProtocolGen, 1);
}

} // namespace
} // namespace pp::dude::product
