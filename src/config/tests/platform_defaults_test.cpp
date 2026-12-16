#include "core/product/Platform.h"
#include "config/PlatformDefaults.h"
#include "core/product/DeploymentProfile.h"
#include "core/base/testing/ScopedEnv.h"

#include <cstdlib>
#include <gtest/gtest.h>
#include <string>
#include "config/types/Names.h"

namespace {

/** PP_ORIGIN set to `value` (nullptr: unset) for the scope; its former name PP_BROWSER_ORIGIN, still read, unset. */
class ScopedOrigin {
public:
  explicit ScopedOrigin(const char* value) : origin_("PP_ORIGIN", value) {}

private:
  pp::core::test::ScopedEnv old_origin_{"PP_BROWSER_ORIGIN", nullptr};
  pp::core::test::ScopedEnv origin_;
};

} // namespace

TEST(PlatformDefaultsTest, DesktopDefaultsMatchExpectedValues) {
  ScopedOrigin origin("https://backend.example.test");
  const pp::dude::config::AppConfig config =
      pp::dude::config::PlatformDefaults::For(pp::dude::config::PlatformKind::Desktop);
  EXPECT_EQ(config.llm.preset, "brief");
  EXPECT_EQ(config.llm.base_url, "https://backend.example.test/api/llm/v1");
  EXPECT_TRUE(config.llm.require_api_key);
  EXPECT_EQ(config.llm.model, "xai");
  EXPECT_EQ(config.search.provider, "duckduckgo");
  EXPECT_EQ(config.promoted_mcp.url, "https://backend.example.test/mcp");
  EXPECT_EQ(config.relay.base_url, "https://backend.example.test/api/relay");
  EXPECT_EQ(config.directory.base_url, "https://backend.example.test/api/relay");
  EXPECT_EQ(config.registration.base_url, "https://backend.example.test/api/relay");
  EXPECT_EQ(config.theme, "themes/base.rcss");
}

TEST(PlatformDefaultsTest, NoOriginLeavesBackendEndpointsEmpty) {
  const pp::dude::config::AppConfig config =
      pp::dude::config::PlatformDefaults::For(pp::dude::config::PlatformKind::Desktop, "");
  EXPECT_TRUE(config.llm.base_url.empty());
  EXPECT_FALSE(config.promoted_mcp.IsConfigured());
  EXPECT_TRUE(config.relay.base_url.empty());
  EXPECT_TRUE(config.directory.base_url.empty());
  EXPECT_TRUE(config.registration.base_url.empty());
}
