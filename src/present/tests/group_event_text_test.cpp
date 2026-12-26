#include "present/GroupEventText.h"

#include "i18n/LocalizationService.h"
#include "conversation/GroupMembershipCodec.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

// The words of a group's membership lines are one function for the transcript and the chat list's preview.

const auto kNames = [](const std::string& account) { return account == "acct-ann" ? std::string("Ann") : account; };

ThreadMessage Event(const GroupMembershipControlType type, const Roe<std::string>& detail, const std::string& text,
                    const std::string& sender) {
  EXPECT_TRUE(detail);
  auto message = GroupMembershipCodec::BuildSystemMessage("t", type, text, *detail, sender);
  EXPECT_TRUE(message);
  return *message;
}

class GroupEventTextTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("zh-Hans");
  }
  void TearDown() override { LocalizationService::Instance().SetPreferredLanguage("en"); }
};

TEST_F(GroupEventTextTest, TheChatListPreviewAndTheTranscriptUseTheSameChineseWords) {
  const auto text =
      GroupEventText(Event(GroupMembershipControlType::MemberJoined,
                           GroupMembershipCodec::EncodeMemberJoined("g", "acct-ann", MemberRole::Member, 2),
                           "Member joined the group", "acct-ann"),
                     kNames, "acct-me");
  ASSERT_TRUE(text);
  EXPECT_EQ(*text, "Ann \xE5\x8A\xA0\xE5\x85\xA5\xE4\xBA\x86\xE7\xBE\xA4\xE8\x81\x8A");
}

TEST_F(GroupEventTextTest, TheStoredEnglishTextsAreRecognisedAsMembershipPreviews) {
  for (const char* stored :
       {"Member joined the group", "You joined the group", "Owner created the group", "Member removed", "Member left",
        "Group ownership transferred", "Ownership transferred; previous owner left", "Group renamed to Sunday hike",
        "The group is full: you were not added", "Group forked", "Forked from group", "Invitation declined",
        "Group dissolved"}) {
    EXPECT_TRUE(IsStoredGroupEventText(stored)) << stored;
  }
  EXPECT_FALSE(IsStoredGroupEventText("see you at 7"));
  EXPECT_FALSE(IsStoredGroupEventText("Member joined the group chat later"));
}

TEST_F(GroupEventTextTest, ADissolvedGroupPreviewNamesTheOwnerOrYou) {
  const auto dissolved = [](const std::string& sender) {
    return Event(GroupMembershipControlType::GroupDissolved,
                 GroupMembershipCodec::EncodeGroupDissolved("group:hike", "acct-ann"), "Group dissolved", sender);
  };
  EXPECT_TRUE(IsStoredGroupEventText("Group dissolved"));
  const auto by_ann = GroupEventText(dissolved("acct-ann"), kNames, "acct-me");
  ASSERT_TRUE(by_ann);
  EXPECT_EQ(*by_ann, "Ann \xE8\xA7\xA3\xE6\x95\xA3\xE4\xBA\x86\xE8\xBF\x99\xE4\xB8\xAA\xE7\xBE\xA4");
  const auto by_me = GroupEventText(dissolved("acct-me"), kNames, "acct-me");
  ASSERT_TRUE(by_me);
  EXPECT_EQ(*by_me, "\xE4\xBD\xA0\xE8\xA7\xA3\xE6\x95\xA3\xE4\xBA\x86\xE8\xBF\x99\xE4\xB8\xAA\xE7\xBE\xA4");
}

TEST_F(GroupEventTextTest, ForkedLinesTellTheTwoSidesApart) {
  const auto source = GroupEventText(
      Event(GroupMembershipControlType::GroupForked, Roe<std::string>(std::string("{}")), "Group forked", "acct-ann"),
      kNames, "acct-me");
  const auto fresh = GroupEventText(Event(GroupMembershipControlType::GroupForked, Roe<std::string>(std::string("{}")),
                                          "Forked from group", "acct-ann"),
                                    kNames, "acct-me");
  ASSERT_TRUE(source && fresh);
  EXPECT_EQ(
      *source,
      "Ann "
      "\xE4\xBB\x8E\xE6\x9C\xAC\xE7\xBE\xA4\xE5\x88\x9B\xE5\xBB\xBA\xE4\xBA\x86\xE6\x96\xB0\xE7\xBE\xA4\xE8\x81\x8A");
  EXPECT_NE(*source, *fresh);
}

// G022: a group made during a call starts with one line saying so, on the maker's side and on the joiner's.
TEST_F(GroupEventTextTest, AGroupMadeInACallSaysSoOnItsFirstLine) {
  GroupMembershipCodec::MemberJoinedPayload made;
  made.group_id = "g";
  made.member_identity = "acct-me";
  made.role = MemberRole::Owner;
  made.roster_epoch = 1;
  made.context = kGroupInviteContextLiveSession;
  const auto maker =
      GroupEventText(Event(GroupMembershipControlType::MemberJoined, GroupMembershipCodec::EncodeMemberJoined(made),
                           kGroupMadeInLiveSessionLine, "acct-me"),
                     kNames, "acct-me");
  ASSERT_TRUE(maker);
  EXPECT_EQ(*maker, Tr("chat.group_event.made_in_call"));
  EXPECT_NE(*maker, kGroupMadeInLiveSessionLine) << "in the reader's language";

  GroupMembershipCodec::MemberJoinedPayload joined = made;
  joined.member_identity = "acct-bo";
  joined.role = MemberRole::Member;
  const auto joiner =
      GroupEventText(Event(GroupMembershipControlType::MemberJoined, GroupMembershipCodec::EncodeMemberJoined(joined),
                           kGroupMadeInLiveSessionLine, "acct-bo"),
                     kNames, "acct-bo");
  ASSERT_TRUE(joiner);
  EXPECT_EQ(*joiner, Tr("chat.group_event.made_in_call"));
  EXPECT_TRUE(IsStoredGroupEventText(kGroupMadeInLiveSessionLine)) << "the chat list words the preview too";
}

// G020: a removal says who removed whom — "Bob removed Ann", "Bob removed you", "You removed Ann".
TEST_F(GroupEventTextTest, ARemovalNamesWhoRemovedWhom) {
  LocalizationService::Instance().SetPreferredLanguage("en");
  const auto names = [](const std::string& account) {
    return account == "acct-ann" ? std::string("Ann") : account == "acct-bob" ? std::string("Bob") : account;
  };
  const auto removal = [](const std::string& member, const std::string& by) {
    return Event(GroupMembershipControlType::MemberRemoved,
                 GroupMembershipCodec::EncodeMemberRemoved("g", member, 4, by), "Member removed", by);
  };
  EXPECT_EQ(GroupEventText(removal("acct-ann", "acct-bob"), names, "acct-me").value_or(""),
            "Bob removed Ann from the group");
  EXPECT_EQ(GroupEventText(removal("acct-me", "acct-bob"), names, "acct-me").value_or(""),
            "Bob removed you from the group");
  EXPECT_EQ(GroupEventText(removal("acct-ann", "acct-me"), names, "acct-me").value_or(""),
            "You removed Ann from the group");
  EXPECT_EQ(GroupEventText(removal("acct-ann", ""), names, "acct-me").value_or(""), "Ann was removed from the group")
      << "an event that does not say who";
}

// G021: a join by link says whose link let them in — "Erin joined by Bob's link", for Erin and for Bob too.
TEST_F(GroupEventTextTest, AJoinByLinkNamesWhoseLinkItWas) {
  LocalizationService::Instance().SetPreferredLanguage("en");
  const auto names = [](const std::string& account) {
    return account == "acct-erin" ? std::string("Erin") : account == "acct-bob" ? std::string("Bob") : account;
  };
  const auto joined = [](const std::string& member, const std::string& by, const bool by_link) {
    GroupMembershipCodec::MemberJoinedPayload payload;
    payload.group_id = "g";
    payload.member_identity = member;
    payload.roster_epoch = 4;
    payload.added_by = by;
    payload.by_link = by_link;
    return Event(GroupMembershipControlType::MemberJoined, GroupMembershipCodec::EncodeMemberJoined(payload),
                 "Member joined the group", by);
  };
  EXPECT_EQ(GroupEventText(joined("acct-erin", "acct-bob", true), names, "acct-me").value_or(""),
            "Erin joined by Bob's link");
  EXPECT_EQ(GroupEventText(joined("acct-me", "acct-bob", true), names, "acct-me").value_or(""),
            "You joined by Bob's link");
  EXPECT_EQ(GroupEventText(joined("acct-erin", "acct-me", true), names, "acct-me").value_or(""),
            "Erin joined by your link");
  EXPECT_EQ(GroupEventText(joined("acct-erin", "acct-bob", false), names, "acct-me").value_or(""), "Bob added Erin")
      << "an invite's add reads as before";
}

// G024: a picture set or taken away says who did it, in the reader's language, and its stored text is a preview.
TEST_F(GroupEventTextTest, APictureLineSaysWhoSetOrRemovedIt) {
  LocalizationService::Instance().SetPreferredLanguage("en");
  const auto picture = [](const std::string& by, const bool taken_away) {
    return Event(
        GroupMembershipControlType::GroupPictureChanged,
        Roe<std::string>(GroupMembershipCodec::EncodeGroupPictureChanged({.group_id = "g", .taken_away = taken_away})),
        taken_away ? "Group picture removed" : "Group picture changed", by);
  };
  EXPECT_EQ(GroupEventText(picture("acct-ann", false), kNames, "acct-me").value_or(""),
            "Ann changed the group picture");
  EXPECT_EQ(GroupEventText(picture("acct-me", false), kNames, "acct-me").value_or(""), "You changed the group picture");
  EXPECT_EQ(GroupEventText(picture("acct-ann", true), kNames, "acct-me").value_or(""), "Ann removed the group picture");
  EXPECT_EQ(GroupEventText(picture("acct-me", true), kNames, "acct-me").value_or(""), "You removed the group picture");
  EXPECT_TRUE(IsStoredGroupEventText("Group picture changed"));
  EXPECT_TRUE(IsStoredGroupEventText("Group picture removed"));
}

// A device's own line on its changes the group does not show: the heading, a sentence per change (three at most), then
// how many more; each says what holds now. Its stored text is a preview, and the preview is the heading alone.
TEST_F(GroupEventTextTest, ChangesNotInTheGroupAreSaidOnePerLineUnderTheHeading) {
  LocalizationService::Instance().SetPreferredLanguage("en");
  using Kind = GroupMembershipCodec::LostChange::Kind;
  using Lines = std::vector<std::string>;
  const auto lost = [](std::vector<GroupMembershipCodec::LostChange> changes) {
    return Event(GroupMembershipControlType::GroupChangesLost,
                 Roe<std::string>(GroupMembershipCodec::EncodeGroupChangesLost({.group_id = "g", .lost = changes})),
                 "Some of your changes aren't in the group", "acct-me");
  };
  const auto lines = [&](std::vector<GroupMembershipCodec::LostChange> changes) {
    return GroupChangesLostLines(lost(std::move(changes)), kNames).value_or(Lines{});
  };
  EXPECT_EQ(lines({{.kind = Kind::Add, .member = "acct-ann"},
                   {.kind = Kind::Add, .member = "acct-bob", .by_link = true},
                   {.kind = Kind::Remove, .member = "acct-ann"}}),
            (Lines{"Some of your changes aren't in the group", "You added Ann, who isn't in the group now.",
                   "acct-bob asked to join by your invite link and isn't in the group now.",
                   "You removed Ann, who is still in the group."}));
  EXPECT_EQ(lines({{.kind = Kind::Rename, .title = "Sunday {name} hike"},
                   {.kind = Kind::LinkAdd, .link_id = "l1"},
                   {.kind = Kind::LinkRevoke, .link_id = "l2"},
                   {.kind = Kind::Other}}),
            (Lines{"Some of your changes aren't in the group",
                   "You named the group \xE2\x80\x9CSunday {name} hike\xE2\x80\x9D, but that isn't its name now.",
                   "An invite link you made doesn't work now.", "An invite link you revoked still works.",
                   "One more of your changes isn't in the group either."}))
      << "a title's marker stays as it is; past three, the rest are counted";
  EXPECT_EQ(lines(std::vector<GroupMembershipCodec::LostChange>(5, {.kind = Kind::LinkAdd})).back(),
            "2 more of your changes aren't in the group either.");
  EXPECT_EQ(lines({{.kind = Kind::Other}}),
            (Lines{"Some of your changes aren't in the group", "One of your changes isn't in the group now."}))
      << "a kind this build does not know is said, not dropped";
  EXPECT_EQ(GroupEventText(lost({{.kind = Kind::Add, .member = "acct-ann"}}), kNames, "acct-me").value_or(""),
            "Some of your changes aren't in the group")
      << "the chat's preview: the heading";
  EXPECT_TRUE(IsStoredGroupEventText("Some of your changes aren't in the group"));
  EXPECT_FALSE(GroupChangesLostLines(
      Event(GroupMembershipControlType::MemberLeft, GroupMembershipCodec::EncodeMemberLeft("g", "acct-ann", 3),
            "Member left", "acct-ann"),
      kNames))
      << "only that line";

  LocalizationService::Instance().SetPreferredLanguage("zh-Hans");
  EXPECT_EQ(lines({{.kind = Kind::Add, .member = "acct-ann"}}),
            (Lines{"\xE7\xBE\xA4\xE9\x87\x8C\xE7\x8E\xB0\xE5\x9C\xA8\xE6\xB2\xA1\xE6\x9C\x89\xE4\xBD\xA0\xE7\x9A\x84"
                   "\xE9\x83\xA8\xE5\x88\x86\xE6\x9B\xB4\xE6\x94\xB9",
                   "\xE4\xBD\xA0\xE6\xB7\xBB\xE5\x8A\xA0\xE7\x9A\x84 Ann "
                   "\xE7\x8E\xB0\xE5\x9C\xA8\xE4\xB8\x8D\xE5\x9C\xA8\xE7\xBE\xA4\xE9\x87\x8C\xE3\x80\x82"}));
}

// A name or a title that holds a line break stays on one line: only the app starts a line in a group's grey pill.
TEST_F(GroupEventTextTest, ANameOrTitleWithALineBreakNeverStartsALineOfItsOwn) {
  LocalizationService::Instance().SetPreferredLanguage("en");
  using Kind = GroupMembershipCodec::LostChange::Kind;
  const std::string forged = "Ann\nYou removed Bob, who is still in the group.\r\xE2\x80\xA8x\xE2\x80\xA9y";
  const auto names = [&](const std::string& account) { return account == "acct-ann" ? forged : account; };
  const auto lost = GroupChangesLostLines(
      Event(GroupMembershipControlType::GroupChangesLost,
            Roe<std::string>(GroupMembershipCodec::EncodeGroupChangesLost(
                {.group_id = "g",
                 .lost = {{.kind = Kind::Add, .member = "acct-ann"}, {.kind = Kind::Rename, .title = "Hike\nNow"}}})),
            "Some of your changes aren't in the group", "acct-me"),
      names);
  ASSERT_TRUE(lost);
  ASSERT_EQ(lost->size(), 3u);
  EXPECT_EQ((*lost)[1], "You added Ann You removed Bob, who is still in the group.  x y, who isn't in the group now.");
  EXPECT_EQ((*lost)[2], "You named the group \xE2\x80\x9CHike Now\xE2\x80\x9D, but that isn't its name now.");
  for (const std::string& line : *lost) {
    EXPECT_EQ(line.find('\n'), std::string::npos) << line;
  }
  const auto left =
      GroupEventText(Event(GroupMembershipControlType::MemberLeft,
                           GroupMembershipCodec::EncodeMemberLeft("g", "acct-ann", 3), "Member left", "acct-ann"),
                     names, "acct-me");
  ASSERT_TRUE(left);
  EXPECT_EQ(left->find('\n'), std::string::npos) << *left;
}

} // namespace
} // namespace pp::dude::present
