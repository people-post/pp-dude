#include "config/BackendProfile.h"
#include "core/product/ProfileManifest.h"
#include "core/product/ProfileRegistry.h"
#include "core/product/DeploymentProfile.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <random>
#include <string>
#include "config/types/Names.h"

namespace {

std::string UniquePath(const char* prefix) {
  const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
  return (std::filesystem::temp_directory_path() /
          (std::string(prefix) + std::to_string(now) + "_" + std::to_string(std::random_device{}())))
      .string();
}

void SetEnv(const char* name, const char* value) {
#ifdef _WIN32
  _putenv_s(name, value ? value : "");
#else
  if (value) {
    setenv(name, value, 1);
  } else {
    unsetenv(name);
  }
#endif
}

/** PP_ORIGIN set to `value` (nullptr: unset); its former name PP_BROWSER_ORIGIN, still read, always unset. */
void SetOriginEnv(const char* value) {
  SetEnv("PP_BROWSER_ORIGIN", nullptr);
  SetEnv("PP_ORIGIN", value);
}

class BackendProfileTest : public ::testing::Test {
protected:
  void SetUp() override {
    pp::core::ResetActiveBackendForTest();
    SetOriginEnv(nullptr);
    data_dir_ = UniquePath("pp_browser_backend_profile_");
    std::filesystem::remove_all(data_dir_);
  }
  void TearDown() override {
    pp::core::ResetActiveBackendForTest();
    std::filesystem::remove_all(data_dir_);
  }
  std::string data_dir_;
};

// This build's custom key prefix (release-compatibility RC022): a tester build's never names a store build's profile.
std::string CustomPrefix() {
  return pp::core::IsTesterBuild() ? "test-custom-" : "custom-";
}

} // namespace

TEST_F(BackendProfileTest, KeysAreStableAndFilesystemSafe) {
  pp::dude::config::AppConfig config;
  config.registration.base_url = "https://Custom.Example.test/api/relay/";
  pp::core::LatchActiveBackend(pp::dude::config::BackendEnv::Custom);
  const std::string key = pp::dude::config::BackendProfileKey(config);
  EXPECT_EQ(key.rfind(CustomPrefix(), 0), 0u);
  EXPECT_EQ(key.size(), CustomPrefix().size() + 12);
  EXPECT_TRUE(pp::dude::config::ProfileRegistry::IsValidProfileId(key));

  config.registration.base_url = "https://custom.example.test/api/relay";
  EXPECT_EQ(pp::dude::config::BackendProfileKey(config), key)
      << "case and a trailing slash do not name another backend";
  config.registration.base_url = "https://other.example.test/api/relay";
  EXPECT_NE(pp::dude::config::BackendProfileKey(config), key);
}

TEST_F(BackendProfileTest, ProdKeyAndEnvOriginKey) {
  pp::dude::config::AppConfig config;
  if (pp::core::IsTesterBuild()) {
    EXPECT_NE(pp::dude::config::BackendProfileKey(config), "prod") << "a tester build never opens prod's profile";
  } else {
    EXPECT_EQ(pp::dude::config::BackendProfileKey(config), "prod");
  }
  SetOriginEnv("https://backend.example.test");
  const std::string key = pp::dude::config::BackendProfileKey(config);
  EXPECT_EQ(key.rfind(CustomPrefix(), 0), 0u);
  SetOriginEnv(nullptr);
}

TEST_F(BackendProfileTest, SavedKeyDiffersFromRunningOneOnlyAfterASwitch) {
  pp::dude::config::AppConfig config;
  pp::core::LatchActiveBackend(pp::dude::config::BackendEnv::Prod);
  EXPECT_EQ(pp::dude::config::SavedBackendKey(config), pp::dude::config::BackendProfileKey(config));

  config.backend.env = "custom";
  config.registration.base_url = "https://custom.example.test/api/relay";
  const std::string custom = pp::dude::config::SavedBackendKey(config);
  EXPECT_EQ(custom.rfind(CustomPrefix(), 0), 0u);
  EXPECT_NE(custom, pp::dude::config::BackendProfileKey(config));

  // Under an origin the loaded URLs are replaced; the saved copies name the custom backend.
  config.registration.base_url = "https://origin.example.test/api/relay";
  config.backend.has_saved_urls = true;
  config.backend.saved_registration.base_url = "https://Custom.Example.test/api/relay/";
  EXPECT_EQ(pp::dude::config::SavedBackendKey(config), custom);

  config.backend.env = "prod";
  EXPECT_EQ(pp::dude::config::SavedBackendKey(config), pp::dude::config::BackendProfileKey(config));
}

TEST_F(BackendProfileTest, SavedKeyIsConstantUnderAnOriginOverride) {
  SetOriginEnv("https://backend.example.test");
  pp::dude::config::AppConfig config;
  config.backend.env = "custom";
  EXPECT_EQ(pp::dude::config::SavedBackendKey(config), pp::dude::config::BackendProfileKey(config));
  SetOriginEnv(nullptr);
}

// Release-compatibility RC022: the keys as each kind of build makes them, with the compiled origins passed in.
namespace {

constexpr pp::dude::config::CompiledOrigins kStore{.prod = "https://prod.example.test"};
constexpr pp::dude::config::CompiledOrigins kTesterAll{.staging = "https://staging.example.test",
                                                       .dev = "https://dev.example.test",
                                                       .kind = pp::dude::config::BuildKind::Tester};
constexpr pp::dude::config::CompiledOrigins kTesterDevOnly{.dev = "https://dev.example.test",
                                                           .kind = pp::dude::config::BuildKind::Tester};
constexpr pp::dude::config::CompiledOrigins kTesterNone{.kind = pp::dude::config::BuildKind::Tester};
constexpr pp::dude::config::BackendEnv kAllEnvs[] = {
    pp::dude::config::BackendEnv::Prod, pp::dude::config::BackendEnv::Staging, pp::dude::config::BackendEnv::Dev,
    pp::dude::config::BackendEnv::Custom};

} // namespace

TEST(BackendProfileKeyTest, ACustomBackendIsSeparatePerBuildKindWithTheSameHash) {
  const std::string url = "https://Custom.Example.test/api/relay/";
  const std::string store = pp::dude::config::CustomBackendId(url, "", "", pp::dude::config::BuildKind::Store);
  const std::string tester = pp::dude::config::CustomBackendId(url, "", "", pp::dude::config::BuildKind::Tester);
  EXPECT_EQ(store.rfind("custom-", 0), 0u);
  EXPECT_EQ(store.size(), 19u);
  EXPECT_EQ(tester.rfind("test-custom-", 0), 0u);
  EXPECT_EQ(tester.size(), 24u);
  EXPECT_EQ(tester.substr(12), store.substr(7)) << "the same hash";
  EXPECT_NE(tester, store);
  EXPECT_TRUE(pp::dude::config::ProfileRegistry::IsValidProfileId(store));
  EXPECT_TRUE(pp::dude::config::ProfileRegistry::IsValidProfileId(tester));
  EXPECT_EQ(pp::dude::config::BackendIdFor(pp::dude::config::BackendEnv::Custom, url, "", "", kStore), store);
  EXPECT_EQ(pp::dude::config::BackendIdFor(pp::dude::config::BackendEnv::Custom, url, "", "", kTesterAll), tester);
}

TEST(BackendProfileKeyTest, ATesterBuildNeverYieldsProdsKey) {
  for (const pp::dude::config::CompiledOrigins& compiled : {kTesterAll, kTesterDevOnly, kTesterNone}) {
    for (const pp::dude::config::BackendEnv env : kAllEnvs) {
      const std::string key =
          pp::dude::config::BackendIdFor(env, "https://custom.example.test/api/relay", "", "", compiled);
      EXPECT_NE(key, "prod");
      EXPECT_NE(key.rfind("custom-", 0), 0u) << key << ": a store build's custom profile";
      EXPECT_TRUE(pp::dude::config::ProfileNetworkAllowed(pp::dude::config::NetworkOfBackend(key),
                                                          pp::dude::config::BuildKind::Tester))
          << key;
    }
  }
  EXPECT_EQ(pp::dude::config::BackendIdFor(pp::dude::config::BackendEnv::Prod, "", "", "", kTesterAll), "staging");
  EXPECT_EQ(pp::dude::config::BackendIdFor(pp::dude::config::BackendEnv::Prod, "", "", "", kTesterDevOnly), "dev");
  EXPECT_EQ(pp::dude::config::BackendIdFor(pp::dude::config::BackendEnv::Staging, "", "", "", kTesterDevOnly), "dev");
  EXPECT_EQ(pp::dude::config::BackendIdFor(pp::dude::config::BackendEnv::Dev, "", "", "", kTesterAll), "dev");
  // Neither staging nor dev compiled: a saved prod runs the custom backend (its URLs; none: no backend) under a tester
  // profile — never prod's.
  EXPECT_EQ(pp::dude::config::BackendIdFor(pp::dude::config::BackendEnv::Prod, "", "", "", kTesterNone),
            pp::dude::config::CustomBackendId("", "", "", pp::dude::config::BuildKind::Tester));
  // A store build, as before.
  EXPECT_EQ(pp::dude::config::BackendIdFor(pp::dude::config::BackendEnv::Prod, "", "", "", kStore), "prod");
  EXPECT_EQ(pp::dude::config::BackendIdFor(pp::dude::config::BackendEnv::Staging, "", "", "", kStore), "prod");
}

// A tester build never opens a profile of an environment it cannot use (its relay id pending): a saved staging whose
// setup could not finish opens the first usable environment's profile (release-compatibility RC022).
TEST(BackendProfileKeyTest, ATesterBuildOpensNoProfileOfAnEnvironmentItCannotUse) {
  constexpr pp::dude::config::CompiledOrigins kStagingPending{.staging = "https://staging.example.test",
                                                              .dev = "https://dev.example.test",
                                                              .staging_relay_id = pp::core::kPendingRelayId,
                                                              .dev_relay_id = "relay:dev",
                                                              .kind = pp::dude::config::BuildKind::Tester};
  constexpr pp::dude::config::CompiledOrigins kBothPending{.staging = "https://staging.example.test",
                                                           .dev = "https://dev.example.test",
                                                           .staging_relay_id = pp::core::kPendingRelayId,
                                                           .dev_relay_id = pp::core::kPendingRelayId,
                                                           .kind = pp::dude::config::BuildKind::Tester};
  for (const pp::dude::config::BackendEnv env :
       {pp::dude::config::BackendEnv::Prod, pp::dude::config::BackendEnv::Staging, pp::dude::config::BackendEnv::Dev}) {
    EXPECT_EQ(pp::dude::config::BackendIdFor(env, "", "", "", kStagingPending), "dev") << pp::core::BackendEnvName(env);
    EXPECT_EQ(pp::dude::config::BackendIdFor(env, "", "", "", kBothPending),
              pp::dude::config::CustomBackendId("", "", "", pp::dude::config::BuildKind::Tester))
        << pp::core::BackendEnvName(env);
  }
  constexpr pp::dude::config::CompiledOrigins kStorePending{.prod = "https://prod.example.test",
                                                            .staging = "https://staging.example.test",
                                                            .prod_relay_id = pp::core::kPendingRelayId,
                                                            .staging_relay_id = pp::core::kPendingRelayId};
  EXPECT_EQ(pp::dude::config::BackendIdFor(pp::dude::config::BackendEnv::Staging, "", "", "", kStorePending), "staging")
      << "a store build: as before";
  EXPECT_EQ(pp::dude::config::BackendIdFor(pp::dude::config::BackendEnv::Prod, "", "", "", kStorePending), "prod");
}

TEST(BackendProfileKeyTest, ATesterBuildOpensNoProfileOnTheMainNetwork) {
  for (const char* store_key : {"prod", "custom-0123456789ab"}) {
    EXPECT_EQ(pp::dude::config::NetworkOfBackend(store_key), pp::dude::config::profile_network::kMain) << store_key;
  }
  EXPECT_EQ(pp::dude::config::NetworkOfBackend("staging"), pp::dude::config::profile_network::kStaging);
  EXPECT_EQ(pp::dude::config::NetworkOfBackend("dev"), pp::dude::config::profile_network::kDev);
  EXPECT_EQ(pp::dude::config::NetworkOfBackend("test-custom-0123456789ab"),
            pp::dude::config::profile_network::kTestCustom);
  EXPECT_EQ(pp::dude::config::NetworkOfBackend("node"), pp::dude::config::profile_network::kNode);
  for (const char* unknown : {"", "qa", "default", "custom-", "test-custom-", "main"}) {
    EXPECT_TRUE(pp::dude::config::NetworkOfBackend(unknown).empty()) << unknown;
  }

  EXPECT_FALSE(pp::dude::config::ProfileNetworkAllowed(pp::dude::config::profile_network::kMain,
                                                       pp::dude::config::BuildKind::Tester));
  EXPECT_TRUE(pp::dude::config::ProfileNetworkAllowed(pp::dude::config::profile_network::kMain,
                                                      pp::dude::config::BuildKind::Store));
  for (const std::string_view both :
       {pp::dude::config::profile_network::kStaging, pp::dude::config::profile_network::kDev}) {
    EXPECT_TRUE(pp::dude::config::ProfileNetworkAllowed(both, pp::dude::config::BuildKind::Tester)) << both;
    EXPECT_TRUE(pp::dude::config::ProfileNetworkAllowed(both, pp::dude::config::BuildKind::Store)) << both;
  }
  EXPECT_TRUE(pp::dude::config::ProfileNetworkAllowed(pp::dude::config::profile_network::kTestCustom,
                                                      pp::dude::config::BuildKind::Tester));
  EXPECT_FALSE(pp::dude::config::ProfileNetworkAllowed(pp::dude::config::profile_network::kTestCustom,
                                                       pp::dude::config::BuildKind::Store));
  for (const pp::dude::config::BuildKind kind :
       {pp::dude::config::BuildKind::Store, pp::dude::config::BuildKind::Tester}) {
    EXPECT_FALSE(pp::dude::config::ProfileNetworkAllowed(pp::dude::config::profile_network::kNode, kind))
        << "pp-node's alone";
    EXPECT_FALSE(pp::dude::config::ProfileNetworkAllowed("", kind));
  }
}

// This build's running key against its kind.
TEST_F(BackendProfileTest, ThisBuildsKeysFollowItsKind) {
  pp::dude::config::AppConfig config;
  for (const pp::dude::config::BackendEnv env : kAllEnvs) {
    pp::core::ResetActiveBackendForTest();
    pp::core::LatchActiveBackend(env);
    EXPECT_TRUE(pp::dude::config::ProfileNetworkAllowed(
        pp::dude::config::NetworkOfBackend(pp::dude::config::BackendProfileKey(config)), pp::core::ThisBuildKind()));
    config.backend.env = pp::core::BackendEnvName(env);
    EXPECT_TRUE(pp::dude::config::ProfileNetworkAllowed(
        pp::dude::config::NetworkOfBackend(pp::dude::config::SavedBackendKey(config)), pp::core::ThisBuildKind()));
  }
}

// profile-model P4 (#745, #747): one rule for the restart banner and push — the saved config selects another backend id
// than the run's. A custom backend's registration URL or org relay edited is one; any other service edited is not.
TEST_F(BackendProfileTest, ASwitchIsPendingWhenTheSavedConfigSelectsAnotherBackendId) {
  pp::core::LatchActiveBackend(pp::dude::config::BackendEnv::Custom);
  pp::dude::config::AppConfig config;
  config.backend.env = "custom";
  config.registration.base_url = "https://custom.example.test/api/relay";
  config.relay.base_url = "https://custom.example.test/api/relay";
  config.relay.relay_id = "relay:custom";
  const std::string running = pp::dude::config::BackendProfileKey(config);
  EXPECT_FALSE(pp::dude::config::BackendSwitchPending(config, running));

  pp::dude::config::AppConfig llm = config;
  llm.llm.base_url = "https://llm.example.test/v1";
  EXPECT_FALSE(pp::dude::config::BackendSwitchPending(llm, running)) << "not part of the id";

  pp::dude::config::AppConfig registration = config;
  registration.registration.base_url = "https://other.example.test/api/relay";
  EXPECT_TRUE(pp::dude::config::BackendSwitchPending(registration, running));

  pp::dude::config::AppConfig relay = config;
  relay.relay.relay_id = "relay:other";
  EXPECT_TRUE(pp::dude::config::BackendSwitchPending(relay, running));

  pp::dude::config::AppConfig other_env = config;
  other_env.backend.env = pp::core::IsTesterBuild() ? "staging" : "prod";
  EXPECT_TRUE(pp::dude::config::BackendSwitchPending(other_env, running));
}
