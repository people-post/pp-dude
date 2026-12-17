#include "view/PeoplePickerLogic.h"

#include <gtest/gtest.h>
#include "view/types/Names.h"

using pp::dude::view::ComputePeoplePickerCta;
using pp::dude::view::PeoplePickerCta;
using pp::dude::view::PeoplePickerMode;

TEST(PeoplePickerLogicTest, FreeModeThresholds) {
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::Free, 0), PeoplePickerCta::Disabled);
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::Free, 1), PeoplePickerCta::Message);
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::Free, 2), PeoplePickerCta::CreateGroup);
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::Free, 5), PeoplePickerCta::CreateGroup);
}

TEST(PeoplePickerLogicTest, CallInviteModesRequireSelection) {
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::GroupCall, 0), PeoplePickerCta::Disabled);
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::GroupCall, 1), PeoplePickerCta::StartCall);
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::CallAddGuest, 0), PeoplePickerCta::Disabled);
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::CallAddGuest, 2), PeoplePickerCta::StartCall);
}

TEST(PeoplePickerLogicTest, GroupMembersModeHasNoCta) {
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::GroupMembers, 0), PeoplePickerCta::Disabled);
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::GroupMembers, 3), PeoplePickerCta::Disabled);
}

TEST(PeoplePickerLogicTest, GroupAddMemberNeedsASelectionAndShowsInvitingWhileSending) {
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::GroupAddMember, 0), PeoplePickerCta::Disabled);
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::GroupAddMember, 1), PeoplePickerCta::Invite);
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::GroupAddMember, 4), PeoplePickerCta::Invite);
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::GroupAddMember, 4, true), PeoplePickerCta::Inviting);
  // Sending with nothing selected cannot happen, but must never be clickable.
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::GroupAddMember, 0, true), PeoplePickerCta::Disabled);
}

TEST(PeoplePickerLogicTest, SendingFlagDoesNotChangeOtherModes) {
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::Free, 2, true), PeoplePickerCta::CreateGroup);
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::GroupCall, 1, true), PeoplePickerCta::StartCall);
}

TEST(PeoplePickerLogicTest, GroupFullAtFiftyDisablesTheUnselectedRows) {
  using pp::dude::view::GroupAddRowDisabled;
  using pp::dude::view::GroupIsFull;
  EXPECT_FALSE(GroupIsFull(10, 39, 50));
  EXPECT_TRUE(GroupIsFull(10, 40, 50));
  EXPECT_TRUE(GroupIsFull(50, 0, 50));
  // Below the limit nothing is disabled; at the limit only the rows not yet picked are.
  EXPECT_FALSE(GroupAddRowDisabled(10, 39, false, 50));
  EXPECT_TRUE(GroupAddRowDisabled(10, 40, false, 50));
  EXPECT_FALSE(GroupAddRowDisabled(10, 40, true, 50));
}

TEST(PeoplePickerLogicTest, AddMemberCandidatesLeaveOutTheRosterAndSelf) {
  using pp::dude::view::AddMemberCandidate;
  const std::vector<AddMemberCandidate> contacts = {
      {"c1", "acct:alice"}, {"c2", "acct:bob"}, {"c3", "acct:me"}, {"c4", ""}, {"c5", "acct:carol"}};
  const std::unordered_set<std::string> roster = {"acct:bob", "acct:me"};
  const std::vector<std::string> ids = pp::dude::view::AddMemberCandidateIds(contacts, roster, "acct:me");
  EXPECT_EQ(ids, (std::vector<std::string>{"c1", "c5"}));
}

TEST(PeoplePickerLogicTest, AddMemberCandidatesKeepPeopleAlreadyInvited) {
  using pp::dude::view::AddMemberCandidate;
  // The list takes no "invited" input: someone invited and not yet answered is a candidate like anyone else.
  const std::vector<AddMemberCandidate> contacts = {{"c1", "acct:alice"}, {"c2", "acct:bob"}};
  const std::vector<std::string> ids = pp::dude::view::AddMemberCandidateIds(contacts, {}, "acct:me");
  EXPECT_EQ(ids, (std::vector<std::string>{"c1", "c2"}));
}

TEST(PeoplePickerLogicTest, InviteNeedsContactHintShowsWhenTheButtonCreatesOrInvites) {
  using pp::dude::view::ShowInviteNeedsContactHint;
  EXPECT_TRUE(ShowInviteNeedsContactHint(ComputePeoplePickerCta(PeoplePickerMode::FromDm, 1)));
  EXPECT_TRUE(ShowInviteNeedsContactHint(ComputePeoplePickerCta(PeoplePickerMode::Free, 2)));
  EXPECT_TRUE(ShowInviteNeedsContactHint(ComputePeoplePickerCta(PeoplePickerMode::GroupAddMember, 1)));
  EXPECT_TRUE(ShowInviteNeedsContactHint(ComputePeoplePickerCta(PeoplePickerMode::GroupAddMember, 1, true)));
  // One person picked in Free mode is a plain chat; calls and the read-only list invite no one to a group.
  EXPECT_FALSE(ShowInviteNeedsContactHint(ComputePeoplePickerCta(PeoplePickerMode::Free, 1)));
  EXPECT_FALSE(ShowInviteNeedsContactHint(ComputePeoplePickerCta(PeoplePickerMode::Free, 0)));
  EXPECT_FALSE(ShowInviteNeedsContactHint(ComputePeoplePickerCta(PeoplePickerMode::FromDm, 0)));
  EXPECT_FALSE(ShowInviteNeedsContactHint(ComputePeoplePickerCta(PeoplePickerMode::GroupCall, 2)));
  EXPECT_FALSE(ShowInviteNeedsContactHint(ComputePeoplePickerCta(PeoplePickerMode::GroupMembers, 2)));
}

// G022: "Make a group…" — everyone in the call but us, each once, all picked; Next with one or more.
TEST(PeoplePickerLogicTest, MakeAGroupFromACallPicksEveryoneElseInIt) {
  EXPECT_EQ(pp::dude::view::CallMakeGroupPick(
                {"account:ann", "account:me", "account:bo", "account:ann", "", "account:cy"}, "account:me"),
            (std::vector<std::string>{"account:ann", "account:bo", "account:cy"}));
  EXPECT_TRUE(pp::dude::view::CallMakeGroupPick({"account:me"}, "account:me").empty());
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::CallMakeGroup, 0), PeoplePickerCta::Disabled)
      << "everyone unticked";
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::CallMakeGroup, 1), PeoplePickerCta::CreateGroup);
  EXPECT_EQ(ComputePeoplePickerCta(PeoplePickerMode::CallMakeGroup, 4), PeoplePickerCta::CreateGroup);
  EXPECT_EQ(pp::dude::view::MinGroupPick(PeoplePickerMode::CallMakeGroup), 1u);
  EXPECT_EQ(pp::dude::view::MinGroupPick(PeoplePickerMode::Free), 2u);
  // People met in the call need not have us as a contact: no "must have added you" hint.
  EXPECT_FALSE(
      pp::dude::view::ShowInviteNeedsContactHint(PeoplePickerCta::CreateGroup, PeoplePickerMode::CallMakeGroup));
  EXPECT_TRUE(pp::dude::view::ShowInviteNeedsContactHint(PeoplePickerCta::CreateGroup, PeoplePickerMode::FromDm));
}

// G022: the default name lists the people (the maker first), three at most, then counts the rest.
TEST(PeoplePickerLogicTest, ACallGroupIsNamedAfterThePeopleInIt) {
  EXPECT_EQ(pp::dude::view::DefaultCallGroupTitle({"Ann", "Bo", "Cy"}, ", ", "Group chat"), "Ann, Bo, Cy");
  EXPECT_EQ(pp::dude::view::DefaultCallGroupTitle({"Ann", "Bo", "Cy", "Di", "Ed"}, ", ", "Group chat"),
            "Ann, Bo, Cy +2");
  EXPECT_EQ(pp::dude::view::DefaultCallGroupTitle({"", "Bo", "Cy"}, ", ", "Group chat"), "Bo, Cy")
      << "a name we lack is skipped";
  EXPECT_EQ(pp::dude::view::DefaultCallGroupTitle({"安", "博"}, "、", "群聊"), "安、博");
  EXPECT_EQ(pp::dude::view::DefaultCallGroupTitle({"", ""}, ", ", "Group chat"), "Group chat");
}

// projects/nav-stacks § 4: the pickers that can go on to name a group have steps; their phone sheet has its own bar.
TEST(PeoplePickerLogicTest, ThePickersThatMakeAGroupHaveSteps) {
  using pp::dude::view::PeoplePickerHasSteps;
  EXPECT_TRUE(PeoplePickerHasSteps(PeoplePickerMode::Free));
  EXPECT_TRUE(PeoplePickerHasSteps(PeoplePickerMode::FromDm));
  EXPECT_TRUE(PeoplePickerHasSteps(PeoplePickerMode::CallMakeGroup));
  EXPECT_FALSE(PeoplePickerHasSteps(PeoplePickerMode::ChooseTargets));
  EXPECT_FALSE(PeoplePickerHasSteps(PeoplePickerMode::GroupMembers));
  EXPECT_FALSE(PeoplePickerHasSteps(PeoplePickerMode::GroupAddMember));
  EXPECT_FALSE(PeoplePickerHasSteps(PeoplePickerMode::GroupCall));
  EXPECT_FALSE(PeoplePickerHasSteps(PeoplePickerMode::CallAddGuest));
  // Every pick that leads to the name step is one with steps.
  for (const PeoplePickerMode mode :
       {PeoplePickerMode::Free, PeoplePickerMode::FromDm, PeoplePickerMode::CallMakeGroup,
        PeoplePickerMode::ChooseTargets, PeoplePickerMode::GroupMembers, PeoplePickerMode::GroupAddMember,
        PeoplePickerMode::GroupCall, PeoplePickerMode::CallAddGuest}) {
    for (const size_t picked : {size_t{1}, size_t{2}, size_t{5}}) {
      if (ComputePeoplePickerCta(mode, picked) == PeoplePickerCta::CreateGroup) {
        EXPECT_TRUE(PeoplePickerHasSteps(mode)) << static_cast<int>(mode);
      }
    }
  }
}
