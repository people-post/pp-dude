// "Has this profile anything of an account?" (DEV/DESIGN-register-later.md, fact 2): a deny-list over file names. A
// fresh profile is not empty (manifest, backends/, relay files, preferences, mesh lists, cache…), and none of that
// counts; each account file on its own does.
#include "storage/ProfileAccountFiles.h"

#include "common/Utilities.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include "storage/types/Names.h"

namespace pp::dude::storage {
namespace {

// What a fresh profile writes before its vault (and things like it): none of it is an account.
const std::vector<std::string> kFreshProfile = {
    "manifest.json",
    "backends",
    "backends/prod/client_compat.json",
    "preferences.json",
    "our_relays.json",
    "relay_pins.json",
    "mesh_directory_nodes.json",
    "mesh_node_reputation.json",
    "mesh_last_good_relays.json",
    "home_brief.json",
    "cache",
};

TEST(ProfileAccountFilesTest, AFreshProfileHasNone) {
  EXPECT_FALSE(ProfileHasAccountFiles({}));
  EXPECT_FALSE(ProfileHasAccountFiles(kFreshProfile));
}

// SessionStore::Initialize writes services.json before any vault exists (a user-set promoted MCP in config.json): a
// fresh install with it is not "old data" (it counts only as a user setting, below).
TEST(ProfileAccountFilesTest, ServicesJsonAloneIsNotAnAccount) {
  EXPECT_FALSE(ProfileHasAccountFiles({"services.json"}));
  std::vector<std::string> paths = kFreshProfile;
  paths.push_back("services.json");
  EXPECT_FALSE(ProfileHasAccountFiles(paths));
}

TEST(ProfileAccountFilesTest, EachAccountFileOnItsOwnCounts) {
  for (const std::string name : {"vault.bin",
                                 "identity.enc",
                                 "own_card.enc",
                                 "secrets.enc",
                                 "grace.bin",
                                 "biometric.bin",
                                 "contacts.json",
                                 "relay_inbox_cursor.json",
                                 "initiation_billing.json",
                                 "payment_promises.json",
                                 "attachment_suppressions.json",
                                 "provider_receipts.json",
                                 "object_index.db",
                                 "our_node_relays.json",
                                 "operator_key.enc",
                                 "threads",
                                 "threads/",
                                 "cas",
                                 "blob_cipher",
                                 "backends/prod/registration.enc",
                                 "backends/custom-1a2b/registration.enc",
                                 "backends/prod/account_locker.json",
                                 "backends/custom-1a2b/account_locker.json"}) {
    std::vector<std::string> paths = kFreshProfile;
    paths.push_back(name);
    EXPECT_TRUE(ProfileHasAccountFiles(paths)) << name;
  }
}

TEST(ProfileAccountFilesTest, LookAlikesDoNotCount) {
  for (const std::string name :
       {"identity.enc.tmp", "vault.bin.bak", "my_threads", "registration.enc", "backends/registration.enc",
        "backends//registration.enc", "backends/prod/x/registration.enc", "backends/prod/x/account_locker.json",
        "account_locker.json", "backends/prod/registration.enc.tmp", "cache/threads", "contacts.json.old"}) {
    EXPECT_FALSE(ProfileHasAccountFiles({name})) << name;
  }
}

// "Nothing to lose" before a restore: a typed model API key or chosen services are content.
TEST(ProfileAccountFilesTest, ATypedKeyOrChosenServicesAreUserSettings) {
  EXPECT_FALSE(ProfileHasUserSettingsFiles({}));
  EXPECT_FALSE(ProfileHasUserSettingsFiles(kFreshProfile));
  EXPECT_TRUE(ProfileHasUserSettingsFiles({"manifest.json", "secrets.enc"}));
  EXPECT_TRUE(ProfileHasUserSettingsFiles({"services.json"}));
  EXPECT_FALSE(ProfileHasUserSettingsFiles({"secrets.enc.tmp", "backends/prod/services.json"}));
}

// The lister reads names only, top level and one level inside each backend.
TEST(ProfileAccountFilesTest, TheListerSeesTheTopLevelAndEachBackendsFiles) {
  const auto dir = std::filesystem::temp_directory_path() / ("pp_account_files_" + util::GenerateUuid());
  std::filesystem::create_directories(dir / "backends" / "prod");
  std::filesystem::create_directories(dir / "cache" / "icons");
  std::ofstream(dir / "manifest.json") << "{}";
  std::ofstream(dir / "cache" / "icons" / "identity.enc") << "x"; // deeper than the lister goes
  EXPECT_FALSE(ProfileHasAccountFiles(ListProfileEntries(dir.string())));

  std::ofstream(dir / "backends" / "prod" / "registration.enc") << "x";
  const std::vector<std::string> listed = ListProfileEntries(dir.string());
  EXPECT_NE(std::find(listed.begin(), listed.end(), "backends/prod/registration.enc"), listed.end());
  EXPECT_TRUE(ProfileHasAccountFiles(listed));

  EXPECT_TRUE(ListProfileEntries((dir / "missing").string()).empty());
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}

// The directory check fails safe (a listing error is not "no files") and sees what the pure check sees.
class ProfileDirCheckTest : public ::testing::Test {
protected:
  void SetUp() override {
    dir_ = std::filesystem::temp_directory_path() / ("pp_account_files_dir_" + util::GenerateUuid());
    std::filesystem::create_directories(dir_ / "backends" / "prod");
  }
  void TearDown() override {
    std::error_code ec;
    std::filesystem::permissions(dir_, std::filesystem::perms::owner_all, std::filesystem::perm_options::add, ec);
    std::filesystem::permissions(dir_ / "backends", std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::add, ec);
    std::filesystem::permissions(dir_ / "backends" / "prod", std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::add, ec);
    std::filesystem::remove_all(dir_, ec);
  }
  std::filesystem::path dir_;
};

TEST_F(ProfileDirCheckTest, AnEmptyPathHasAccountFilesSoTheForkIsShown) {
  EXPECT_TRUE(ProfileDirHasAccountFiles(""));
}

TEST_F(ProfileDirCheckTest, AMissingDirectoryAndAFreshOneHaveNone) {
  EXPECT_FALSE(ProfileDirHasAccountFiles((dir_ / "missing").string()));
  std::ofstream(dir_ / "manifest.json") << "{}";
  EXPECT_FALSE(ProfileDirHasAccountFiles(dir_.string()));
  std::ofstream(dir_ / "backends" / "prod" / "account_locker.json") << "{}";
  EXPECT_TRUE(ProfileDirHasAccountFiles(dir_.string()));
}

TEST_F(ProfileDirCheckTest, AnUnreadableDirectoryCountsAsHavingAccountFiles) {
  std::ofstream(dir_ / "manifest.json") << "{}";
  std::filesystem::permissions(dir_, std::filesystem::perms::none, std::filesystem::perm_options::replace);
  std::error_code ec;
  if (std::filesystem::directory_iterator probe(dir_, ec); !ec) {
    GTEST_SKIP() << "the directory is still readable (running as a privileged user)";
  }
  EXPECT_TRUE(ProfileDirHasAccountFiles(dir_.string()));
}

TEST_F(ProfileDirCheckTest, AnUnreadableBackendDirectoryCountsAsHavingAccountFiles) {
  std::filesystem::permissions(dir_ / "backends" / "prod", std::filesystem::perms::none,
                               std::filesystem::perm_options::replace);
  std::error_code ec;
  if (std::filesystem::directory_iterator probe(dir_ / "backends" / "prod", ec); !ec) {
    GTEST_SKIP() << "the directory is still readable (running as a privileged user)";
  }
  EXPECT_TRUE(ProfileDirHasAccountFiles(dir_.string()));
}

} // namespace
} // namespace pp::dude::storage
