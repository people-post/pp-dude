#include "config/LlmPreset.h"
#include "core/product/DeploymentProfile.h"
#include "core/base/testing/ScopedEnv.h"

#include <gtest/gtest.h>

#include <cstdlib>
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

constexpr const char* kOrigin = "https://backend.example.test";

} // namespace

TEST(LlmPresetTest, DefaultModelForKnownPresets) {
  EXPECT_EQ(pp::dude::config::DefaultModelForPreset("brief"), "xai");
  EXPECT_EQ(pp::dude::config::DefaultModelForPreset("cloud"), "gpt-4o-mini");
  EXPECT_EQ(pp::dude::config::DefaultModelForPreset("ollama"), "llama3.2");
  EXPECT_TRUE(pp::dude::config::DefaultModelForPreset("custom").empty());
}

TEST(LlmPresetTest, NormalizeReplacesPresetNameAsModel) {
  ScopedOrigin origin(kOrigin);
  pp::dude::config::AppConfig config;
  config.llm.preset = "brief";
  config.llm.model = "brief";
  config.llm.api_key = "should-clear";
  pp::dude::config::NormalizeLlmConfig(config);
  EXPECT_EQ(config.llm.model, "xai");
  EXPECT_EQ(config.llm.base_url, "https://backend.example.test/api/llm/v1");
  EXPECT_TRUE(config.llm.api_key.empty());
  EXPECT_TRUE(config.llm.require_api_key);
}

TEST(LlmPresetTest, NormalizeKeepsExplicitModelOverride) {
  pp::dude::config::AppConfig config;
  config.llm.preset = "brief";
  config.llm.model = "grok-custom-override";
  pp::dude::config::NormalizeLlmConfig(config);
  EXPECT_EQ(config.llm.model, "grok-custom-override");
}

TEST(LlmPresetTest, NormalizeFillsEmptyModel) {
  pp::dude::config::AppConfig config;
  config.llm.preset = "ollama";
  config.llm.model.clear();
  pp::dude::config::NormalizeLlmConfig(config);
  EXPECT_EQ(config.llm.model, "llama3.2");
  EXPECT_EQ(config.llm.base_url, "http://localhost:11434/v1");
}

TEST(LlmPresetTest, BriefPresetWithoutOriginHasEmptyBaseUrl) {
  ScopedOrigin origin(nullptr);
  if (pp::core::BackendOrigin().empty()) { // this run's backend has no compiled origin (a tester build's staging may)
    pp::dude::config::AppConfig config;
    config.llm.preset = "brief";
    pp::dude::config::NormalizeLlmConfig(config);
    EXPECT_TRUE(config.llm.base_url.empty());
    EXPECT_TRUE(pp::dude::config::BriefLlmServiceBaseUrl(config).empty());
  }
}
