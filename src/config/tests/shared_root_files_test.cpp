// The data root's shared files — config.json, profiles.json, machine.json — are read by every build on the device: a
// tester build and the store build share one data container on a phone (release-compatibility RC022). Their versions
// change only in a release; a tester build may only add optional keys, which older builds drop or ignore
// (docs/contracts/DATA_LAYOUT.md § Shared root files).
#include "config/BackendProfile.h"
#include "config/Config.h"
#include "core/product/ProfileManifest.h"
#include "core/product/ProfileRegistry.h"
#include "config/UserPreferences.h"
#include "core/product/DeploymentProfile.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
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

std::string ReadText(const std::string& path) {
  std::ifstream in(path);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void WriteText(const std::string& path, const std::string& text) {
  std::filesystem::create_directories(std::filesystem::path(path).parent_path());
  std::ofstream out(path);
  out << text;
}

/** No PP_ORIGIN, nor its former name PP_BROWSER_ORIGIN (still read). */
void UnsetOriginEnv() {
  for (const char* name : {"PP_ORIGIN", "PP_BROWSER_ORIGIN"}) {
#ifdef _WIN32
    _putenv_s(name, "");
#else
    unsetenv(name);
#endif
  }
}

class SharedRootFilesTest : public ::testing::Test {
protected:
  void SetUp() override {
    pp::core::ResetActiveBackendForTest();
    UnsetOriginEnv();
    data_dir_ = UniquePath("pp_browser_shared_root_");
    std::filesystem::remove_all(data_dir_);
  }
  void TearDown() override {
    pp::core::ResetActiveBackendForTest();
    std::filesystem::remove_all(data_dir_);
  }
  std::string ProfileDir(const std::string& id) const {
    return (std::filesystem::path(data_dir_) / "profiles" / id).string();
  }
  std::string data_dir_;
};

} // namespace

// A deliberate pin. Bumping one of these is a release decision, not a tester build's: every build on the device reads
// these files, and an older build refuses a newer version (it would not start). Before changing a number here, read
// DATA_LAYOUT.md § Shared root files (release-compatibility RC022) — the bump ships in a release, never first in a
// tester build.
TEST(SharedRootFileVersionsTest, EachRootFilesVersionIsPinned) {
  EXPECT_EQ(pp::dude::config::Config::kConfigVersion, 1) << "config.json config_version";
  // 2: the network layout (profile-model P1), bumped before release 1, when no store build existed (#752).
  EXPECT_EQ(pp::dude::config::ProfileRegistry::kSchemaVersion, 2) << "profiles.json schema_version";
  EXPECT_EQ(pp::dude::config::MachinePreferences::kSchemaVersion, 1) << "machine.json schema_version";
}

// A tester build made its profiles (staging, dev, test-custom-…) in the shared profiles.json; the store build reads
// that file, goes back to its own prod profile, keeps every entry and pointer, and changes no tester profile.
TEST_F(SharedRootFilesTest, AStoreBuildReadsAProfilesFileATesterBuildWrote) {
  const std::string tester_custom =
      pp::dude::config::CustomBackendId("https://custom.example.test", "", "", pp::dude::config::BuildKind::Tester);
  std::string store_prod;
  {
    auto store = pp::dude::config::ProfileRegistry::Load(data_dir_);
    ASSERT_TRUE(static_cast<bool>(store));
    ASSERT_TRUE(static_cast<bool>(store->SelectProfileForBackend("prod", pp::dude::config::profile_network::kMain)));
    store_prod = store->ActiveProfileId();
  }
  std::string tester_staging;
  {
    auto tester = pp::dude::config::ProfileRegistry::Load(data_dir_);
    ASSERT_TRUE(static_cast<bool>(tester));
    ASSERT_TRUE(static_cast<bool>(tester->SelectProfileForBackend("dev", pp::dude::config::profile_network::kDev)));
    ASSERT_TRUE(static_cast<bool>(
        tester->SelectProfileForBackend(tester_custom, pp::dude::config::profile_network::kTestCustom)));
    ASSERT_TRUE(
        static_cast<bool>(tester->SelectProfileForBackend("staging", pp::dude::config::profile_network::kStaging)));
    tester_staging = tester->ActiveProfileId();
  }
  const std::string staging_manifest =
      ReadText((std::filesystem::path(ProfileDir(tester_staging)) / "manifest.json").string());

  auto registry = pp::dude::config::ProfileRegistry::Load(data_dir_);
  ASSERT_TRUE(static_cast<bool>(registry));
  EXPECT_EQ(registry->Profiles().size(), 4u);
  ASSERT_TRUE(static_cast<bool>(registry->SelectProfileForBackend("prod", pp::dude::config::profile_network::kMain)));
  EXPECT_EQ(registry->ActiveProfileId(), store_prod) << "the store build's own profile";

  auto reloaded = pp::dude::config::ProfileRegistry::Load(data_dir_);
  ASSERT_TRUE(static_cast<bool>(reloaded));
  EXPECT_EQ(reloaded->Profiles().size(), 4u) << "the tester build's entries are kept";
  EXPECT_EQ(reloaded->BackendPointers().at("staging"), tester_staging) << "and its pointers";
  EXPECT_EQ(ReadText((std::filesystem::path(ProfileDir(tester_staging)) / "manifest.json").string()), staging_manifest);

  // A store build's custom backend at the same URL is a profile of its own, on main, not the tester build's.
  ASSERT_TRUE(static_cast<bool>(reloaded->SelectProfileForBackend(
      pp::dude::config::CustomBackendId("https://custom.example.test", "", "", pp::dude::config::BuildKind::Store),
      pp::dude::config::profile_network::kMain)));
  EXPECT_NE(reloaded->ActiveProfileId(), reloaded->BackendPointers().at(tester_custom));
  EXPECT_EQ(reloaded->Profiles().size(), 5u);
}

// The other way round: a tester build on a device with the store build's prod profile makes its own on its network and
// leaves prod's manifest as it was; prod's profile is on main, which a tester build never opens.
TEST_F(SharedRootFilesTest, ATesterBuildMakesItsOwnProfileBesideTheStoreBuilds) {
  auto registry = pp::dude::config::ProfileRegistry::Load(data_dir_);
  ASSERT_TRUE(static_cast<bool>(registry));
  ASSERT_TRUE(static_cast<bool>(registry->SelectProfileForBackend("prod", pp::dude::config::profile_network::kMain)));
  const std::string prod_dir = registry->ActiveProfileDataDir();
  const std::string prod_manifest = ReadText((std::filesystem::path(prod_dir) / "manifest.json").string());

  constexpr pp::dude::config::CompiledOrigins kTester{.staging = "https://staging.example.test",
                                                      .kind = pp::dude::config::BuildKind::Tester};
  const std::string key =
      pp::dude::config::BackendIdFor(pp::dude::config::BackendEnv::Prod, "", "", "", kTester); // a saved prod
  ASSERT_EQ(key, "staging");
  const std::string_view network = pp::dude::config::NetworkOfBackend(key);
  ASSERT_TRUE(pp::dude::config::ProfileNetworkAllowed(network, pp::dude::config::BuildKind::Tester));
  ASSERT_TRUE(static_cast<bool>(registry->SelectProfileForBackend(key, network)));
  EXPECT_NE(registry->ActiveProfileDataDir(), prod_dir);
  EXPECT_FALSE(pp::dude::config::ProfileNetworkAllowed(pp::core::ReadProfileManifest(prod_dir).network,
                                                       pp::dude::config::BuildKind::Tester));
  EXPECT_EQ(ReadText((std::filesystem::path(prod_dir) / "manifest.json").string()), prod_manifest) << "untouched";
}

// The saved choice survives a build that cannot run it: a tester build reading `prod` (or a store build reading a
// staging / dev it has no origin for) runs another, and a save writes the file's choice back.
TEST_F(SharedRootFilesTest, ABuildThatCannotRunTheSavedChoiceDoesNotRewriteIt) {
  const pp::dude::config::CompiledOrigins compiled = pp::core::BuildCompiledOrigins();
  const char* unavailable = nullptr;
  for (const pp::dude::config::BackendEnv env :
       {pp::dude::config::BackendEnv::Prod, pp::dude::config::BackendEnv::Staging, pp::dude::config::BackendEnv::Dev}) {
    if (!pp::core::BackendAvailableIn(env, compiled)) {
      unavailable = pp::core::BackendEnvName(env);
      break;
    }
  }
  if (unavailable == nullptr) {
    GTEST_SKIP() << "this build runs every environment (a store build with staging and dev compiled)";
  }
  if (pp::core::IsTesterBuild()) {
    EXPECT_STREQ(unavailable, "prod");
  }
  const std::string path = (std::filesystem::path(data_dir_) / "config.json").string();
  WriteText(path, std::string(R"({"config_version": 1, "backend": {"env": ")") + unavailable + R"("}})");
  auto loaded = pp::dude::config::Config::LoadFromFile(path);
  ASSERT_TRUE(static_cast<bool>(loaded));
  EXPECT_EQ(loaded->backend.env, pp::core::BackendEnvName(pp::core::ActiveBackend())) << "runs what this build can";
  EXPECT_NE(loaded->backend.env, unavailable);
  EXPECT_EQ(loaded->backend.unavailable_env, unavailable);

  ASSERT_TRUE(static_cast<bool>(pp::dude::config::Config::SaveToFile(path, *loaded)));
  const std::string text = ReadText(path);
  EXPECT_NE(text.find(std::string("\"env\": \"") + unavailable + "\""), std::string::npos) << text;

  pp::core::ResetActiveBackendForTest();
  auto again = pp::dude::config::Config::LoadFromFile(path);
  ASSERT_TRUE(static_cast<bool>(again));
  EXPECT_EQ(again->backend.unavailable_env, unavailable) << "still the file's choice";
}

// A tester build whose staging / dev is compiled with a pending relay id (its operator set not made yet) cannot use it:
// a saved one (the user's half-done setup there) runs the first usable environment, and the file keeps the choice.
TEST_F(SharedRootFilesTest, ATesterBuildKeepsASavedEnvironmentItCannotUse) {
  if (!pp::core::IsTesterBuild()) {
    GTEST_SKIP() << "a store build ignores the relay ids for this (the ctest run with -DPP_TESTER_BUILD=ON checks it)";
  }
  const pp::dude::config::CompiledOrigins compiled = pp::core::BuildCompiledOrigins();
  int checked = 0;
  for (const pp::dude::config::BackendEnv env :
       {pp::dude::config::BackendEnv::Staging, pp::dude::config::BackendEnv::Dev}) {
    if (*pp::core::CompiledOriginFor(env, compiled) == '\0' || pp::core::BackendAvailableIn(env, compiled)) {
      continue; // not compiled, or usable
    }
    ++checked;
    const char* saved = pp::core::BackendEnvName(env);
    pp::core::ResetActiveBackendForTest();
    const std::string path = (std::filesystem::path(data_dir_) / "config.json").string();
    WriteText(path, std::string(R"({"config_version": 1, "backend": {"env": ")") + saved + R"("}})");
    auto loaded = pp::dude::config::Config::LoadFromFile(path);
    ASSERT_TRUE(static_cast<bool>(loaded));
    EXPECT_EQ(pp::core::ActiveBackend(), pp::core::FallbackBackendIn(compiled)) << saved;
    EXPECT_NE(pp::core::ActiveBackend(), env);
    EXPECT_EQ(loaded->backend.unavailable_env, saved);
    EXPECT_NE(pp::dude::config::BackendProfileKey(*loaded), saved) << "its profile is not opened";
    ASSERT_TRUE(static_cast<bool>(pp::dude::config::Config::SaveToFile(path, *loaded)));
    EXPECT_NE(ReadText(path).find(std::string("\"env\": \"") + saved + "\""), std::string::npos) << "kept";
  }
  if (checked == 0) {
    GTEST_SKIP() << "this tester build compiles no staging / dev with a pending relay id";
  }
}

TEST_F(SharedRootFilesTest, AChoiceThisBuildRunsIsSavedAsIs) {
  const std::string path = (std::filesystem::path(data_dir_) / "config.json").string();
  WriteText(path, R"({"config_version": 1, "backend": {"env": "custom"}})");
  auto loaded = pp::dude::config::Config::LoadFromFile(path);
  ASSERT_TRUE(static_cast<bool>(loaded));
  EXPECT_EQ(loaded->backend.env, "custom");
  EXPECT_TRUE(loaded->backend.unavailable_env.empty());
  ASSERT_TRUE(static_cast<bool>(pp::dude::config::Config::SaveToFile(path, *loaded)));
  EXPECT_NE(ReadText(path).find("\"env\": \"custom\""), std::string::npos);
}
