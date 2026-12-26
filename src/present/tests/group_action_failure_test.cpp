#include "present/ChatPresenter.h"

#include "i18n/LocalizationService.h"
#include "conversation/types/GroupSendErrors.h"

#include <gtest/gtest.h>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

// The peer sheet shows these lines instead of the engine's English error text.
class GroupActionFailureTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
  }
};

TEST_F(GroupActionFailureTest, EngineErrorsMapToLocalizedLines) {
  EXPECT_EQ(GroupActionFailureText(Error("Only the group owner may rename the group for everyone")),
            "Only the group owner can do this.");
  EXPECT_EQ(GroupActionFailureText(Error("Only the group owner may remove members")),
            "Only the group owner can do this.");
  EXPECT_EQ(GroupActionFailureText(Error("Group title required")), "Enter a name");
  EXPECT_EQ(GroupActionFailureText(Error(group_roster_sync::kGroupDissolvedError)), "This group was dissolved.");
  EXPECT_EQ(GroupActionFailureText(Error(kGroupRenameNotSetError)),
            "The name wasn't changed. Try again once the group's owner has been online.");
  EXPECT_EQ(GroupActionFailureText(Error(kGroupLinksAtMostError)),
            "You already have 2 invite links for this group. Revoke one to make another.");
  EXPECT_EQ(
      GroupActionFailureText(Error(kGroupLinkPlaceSoonError)),
      "A link of yours that someone revoked still counts until the group's owner has been online. Try again later.");
  EXPECT_EQ(GroupActionFailureText(Error(kGroupLinkNoRoomError)),
            "This group has no room for another invite link right now. Try again later.");
}

TEST_F(GroupActionFailureTest, AnUnknownErrorNeverShowsItsRawText) {
  const std::string text = GroupActionFailureText(Error("sqlite3: disk I/O error"));
  EXPECT_EQ(text, "Couldn't update the group. Please try again.");
  EXPECT_EQ(text.find("sqlite"), std::string::npos);
  LocalizationService::Instance().SetPreferredLanguage("zh-Hans");
  EXPECT_EQ(GroupActionFailureText(Error("sqlite3: disk I/O error")), "暂时无法更新群。请稍后再试。");
  LocalizationService::Instance().SetPreferredLanguage("en");
}

} // namespace
} // namespace pp::dude::present
