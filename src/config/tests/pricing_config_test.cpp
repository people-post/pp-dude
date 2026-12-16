#include "config/Config.h"
#include "config/ConfigJson.h"
#include "common/ValueJson.h"

#include <gtest/gtest.h>
#include "config/types/Names.h"

namespace {

TEST(PricingConfigTest, RoundTripsInitiationFloor) {
  pp::dude::config::AppConfig config;
  config.initiation_floor = 1234;
  const pp::dude::config::Object out = pp::dude::config::AppConfigToObject(config);
  ASSERT_TRUE(out.contains("initiation_floor"));
  EXPECT_EQ(out.getIf<int64_t>("initiation_floor"), 1234);

  pp::dude::config::AppConfig parsed;
  pp::dude::config::AppConfigFromObject(out, parsed);
  EXPECT_EQ(parsed.initiation_floor, 1234);

  pp::dude::config::AppConfig missing;
  pp::dude::config::Object bare;
  bare.set("theme", "themes/base.rcss");
  pp::dude::config::AppConfigFromObject(bare, missing);
  EXPECT_EQ(missing.initiation_floor, 0);
}

} // namespace
