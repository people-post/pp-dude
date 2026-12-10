// "Has this profile anything of an account?" (DEV/DESIGN-register-later.md, fact 2): a deny-list over file names. A
// fresh profile is not empty (manifest, backends/, relay files, preferences, mesh lists, cache…), and none of that
// counts; each account file on its own does.
#include "lib/storage/ProfileAccountFiles.h"

#include "common/Utilities.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace pbr {
namespace {

// What a fresh profile writes before its vault (and things like it): none of it is an account.
const std::vector<std::string> kFreshProfile = {
    "manifest.json",
    "backends",
    "backends/prod/account_locker.json",
    "backends/prod/client_compat.json",
    "preferences.json",
    "our_relays.json",
    "our_node_relays.json",
    "relay_pins.json",
    "mesh_directory_nodes.json",
    "mesh_node_reputation.json",
    "mesh_last_good_relays.json",
    "provider_receipts.json",
    "home_brief.json",
    "cache",
};

TEST(ProfileAccountFilesTest, AFreshProfileHasNone) {
  EXPECT_FALSE(ProfileHasAccountFiles({}));
  EXPECT_FALSE(ProfileHasAccountFiles(kFreshProfile));
}

TEST(ProfileAccountFilesTest, EachAccountFileOnItsOwnCounts) {
  for (const std::string name :
       {"vault.bin", "identity.enc", "own_card.enc", "secrets.enc", "grace.bin", "biometric.bin", "contacts.json",
        "relay_inbox_cursor.json", "initiation_billing.json", "payment_promises.json", "attachment_suppressions.json",
        "services.json", "threads", "threads/", "cas", "blob_cipher", "backends/prod/registration.enc",
        "backends/custom-1a2b/registration.enc"}) {
    std::vector<std::string> paths = kFreshProfile;
    paths.push_back(name);
    EXPECT_TRUE(ProfileHasAccountFiles(paths)) << name;
  }
}

TEST(ProfileAccountFilesTest, LookAlikesDoNotCount) {
  for (const std::string name :
       {"identity.enc.tmp", "vault.bin.bak", "my_threads", "registration.enc", "backends/registration.enc",
        "backends//registration.enc", "backends/prod/x/registration.enc", "backends/prod/registration.enc.tmp",
        "cache/threads", "contacts.json.old"}) {
    EXPECT_FALSE(ProfileHasAccountFiles({name})) << name;
  }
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

} // namespace
} // namespace pbr
