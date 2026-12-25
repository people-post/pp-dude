// A tap on someone in a group, wherever they are shown (GroupMemberActions): their page opens, and whoever may
// manage them finds the admin card there, whose actions change the roster and tell the holder (the member list) so.
// The ports are fakes: one group chat with its owner (us), an admin and a member.
#include "present/contacts/GroupMemberActions.h"

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

GroupRosterMember Member(const std::string& identity, const std::string& contact_id, const MemberRole role) {
  GroupRosterMember member;
  member.member_identity = identity;
  member.contact_id = contact_id;
  member.role = role;
  return member;
}

class GroupMemberActionsTest : public ::testing::Test {
protected:
  GroupMemberActionsTest() {
    roster = {Member("acct-me", "", MemberRole::Owner), Member("acct-ann", "c-ann", MemberRole::Member),
              Member("acct-bo", "", MemberRole::Member)};
    contacts.snapshot = []() {
      MessagingView view;
      view.initialized = true;
      return view;
    };
    contacts.get_contact = [](const std::string& id) {
      if (id != "c-ann") {
        return Roe<std::optional<Contact>>(std::optional<Contact>());
      }
      Contact ann;
      ann.id = "c-ann";
      ann.display_name = "Ann";
      return Roe<std::optional<Contact>>(std::optional<Contact>(ann));
    };
    contacts.notify_thread_changed = [this]() { ++chats_told; };
    picker.get_thread = [](const std::string& thread_id) {
      if (thread_id != "t-group") {
        return Roe<std::optional<Thread>>(std::optional<Thread>());
      }
      Thread thread;
      thread.id = thread_id;
      thread.kind = ThreadKind::Group;
      thread.group_id = "g1";
      return Roe<std::optional<Thread>>(std::optional<Thread>(thread));
    };
    picker.list_group_roster = [this](const std::string&) { return Roe<std::vector<GroupRosterMember>>(roster); };
    picker.local_account_identity = []() { return std::optional<std::string>("acct-me"); };
    picker.is_local_owner = [this](const std::string&) { return Roe<bool>(we_own); };
    picker.local_group_role = [this](const std::string&) { return std::optional<MemberRole>(our_role); };
    picker.set_member_role = [this](const std::string& group_id, const std::string& identity, const MemberRole role) {
      roles_set.push_back(group_id + ":" + identity + ":" + (role == MemberRole::Admin ? "admin" : "member"));
      return Roe<void>();
    };
    picker.remove_member_by_identity = [this](const std::string& group_id, const std::string& identity) {
      removed.push_back(group_id + ":" + identity);
      return Roe<void>();
    };
    notify.push_contact = [this](const std::string& contact_id) { pages.push_back("contact:" + contact_id); };
    notify.push_member = [this](const std::string& account, const std::string&, const std::string&, bool) {
      pages.push_back("member:" + account);
    };
    notify.set_group_admin = [this](GroupAdminCard card) { cards.push_back(std::move(card)); };
    feedback.show_confirm_destructive = [this](const std::string&, const std::string&,
                                               std::function<void(bool)> on_result, const std::string&) {
      ++asked;
      on_result(confirm);
    };
  }

  MessagingContactsPorts contacts;
  MessagingPeoplePickerPorts picker;
  ContactsNotifyPorts notify;
  ShellFeedbackPorts feedback;
  std::vector<GroupRosterMember> roster;
  bool we_own = true;
  MemberRole our_role = MemberRole::Owner;
  bool confirm = true;
  int asked = 0;
  int chats_told = 0;
  std::vector<std::string> roles_set;
  std::vector<std::string> removed;
  std::vector<std::string> pages;
  std::vector<GroupAdminCard> cards;
  std::vector<std::string> changed;
  GroupMemberActions actions{{picker, contacts, notify, feedback},
                             [this](const std::string& group_id) { changed.push_back(group_id); }};
};

TEST_F(GroupMemberActionsTest, ATapOpensTheirPageWithTheOwnersAdminCard) {
  actions.TapInChat("t-group", "acct-ann");
  EXPECT_EQ(pages, (std::vector<std::string>{"contact:c-ann"})) << "a contact: their contact page";
  ASSERT_EQ(cards.size(), 1u);
  EXPECT_TRUE(cards[0].can_remove);
  EXPECT_TRUE(cards[0].can_set_admin);
  EXPECT_FALSE(cards[0].is_admin);

  actions.TapInChat("t-group", "acct-bo");
  EXPECT_EQ(pages.back(), "member:acct-bo") << "not a contact: their member page";
}

TEST_F(GroupMemberActionsTest, OurOwnRowAndSomeoneNotInTheGroupDoNothing) {
  actions.TapInChat("t-group", "acct-me");
  actions.TapInChat("t-group", "acct-nobody");
  actions.TapInChat("t-direct", "acct-ann");
  EXPECT_TRUE(pages.empty());
  EXPECT_TRUE(cards.empty());
}

TEST_F(GroupMemberActionsTest, AMemberWhoIsNotTheOwnerGetsTheirPageAndACardWithTheirRoleOnly) {
  we_own = false;
  our_role = MemberRole::Member;
  actions.TapInChat("t-group", "acct-ann");
  EXPECT_EQ(pages, (std::vector<std::string>{"contact:c-ann"}));
  // Their role in the group shows on their page, with nothing to manage.
  ASSERT_EQ(cards.size(), 1u);
  EXPECT_FALSE(cards[0].role_text.empty());
  EXPECT_FALSE(cards[0].can_remove);
  EXPECT_FALSE(cards[0].can_set_admin);
  EXPECT_FALSE(cards[0].can_reinvite);
}

TEST_F(GroupMemberActionsTest, AProfileOpenedFromTheChatGetsTheCardByContactOrAccount) {
  actions.OfferAdminCardInChat("t-group", "c-ann");
  actions.OfferAdminCardInChat("t-group", "acct-bo");
  EXPECT_TRUE(pages.empty()) << "the profile is already open";
  ASSERT_EQ(cards.size(), 2u);
  EXPECT_TRUE(cards[0].can_remove);
  EXPECT_TRUE(cards[1].can_remove);
}

TEST_F(GroupMemberActionsTest, MakeAdminTurnsTheCardRoundAndTellsTheList) {
  actions.TapInChat("t-group", "acct-ann");
  ASSERT_EQ(cards.size(), 1u);
  cards[0].set_admin();
  EXPECT_EQ(roles_set, (std::vector<std::string>{"g1:acct-ann:admin"}));
  ASSERT_EQ(cards.size(), 2u);
  EXPECT_TRUE(cards[1].is_admin) << "now offering Remove as admin";
  EXPECT_EQ(chats_told, 1);
  EXPECT_EQ(changed, (std::vector<std::string>{"g1"}));
}

TEST_F(GroupMemberActionsTest, RemoveAsksThenRemovesAndTheirPageCloses) {
  actions.TapInChat("t-group", "acct-ann");
  ASSERT_EQ(cards.size(), 1u);
  confirm = false;
  int closed = 0;
  cards[0].remove([&closed]() { ++closed; });
  EXPECT_EQ(asked, 1);
  EXPECT_TRUE(removed.empty()) << "not removed without a yes";
  EXPECT_EQ(closed, 0);
  EXPECT_TRUE(changed.empty());

  confirm = true;
  cards[0].remove([&closed]() { ++closed; });
  EXPECT_EQ(removed, (std::vector<std::string>{"g1:acct-ann"}));
  EXPECT_EQ(closed, 1);
  EXPECT_EQ(chats_told, 1);
  EXPECT_EQ(changed, (std::vector<std::string>{"g1"}));
}

// The owner re-invites someone invited and not joined: once the invite is sent, the holder is told the group changed
// (the member list reads it again, the row says invited again); one not sent says so and changes nothing.
TEST_F(GroupMemberActionsTest, AReinviteSentTellsTheHolderAndOneNotSentSaysSo) {
  std::vector<std::string> invited;
  GroupInviteBatchResult answer;
  picker.invite_members_async = [&](const std::string& group_id, std::vector<std::string> ids,
                                    std::function<void(GroupInviteBatchResult)> done) {
    invited.push_back(group_id + ":" + ids.front());
    done(answer);
  };
  std::vector<std::string> toasts;
  feedback.show_toast = [&toasts](const std::string& text, ToastDuration) { toasts.push_back(text); };
  GroupMemberActions reinviting{{picker, contacts, notify, feedback},
                                [this](const std::string& group_id) { changed.push_back(group_id); }};
  GroupMemberRow row;
  row.identity = "acct-ann";
  row.contact_id = "c-ann";
  row.title = "Ann";
  row.invited = true;
  reinviting.Tap(row, "g1", MemberRole::Owner, /*is_self=*/false);
  ASSERT_EQ(cards.size(), 1u);
  ASSERT_TRUE(cards[0].can_reinvite);

  answer.failed.emplace_back("c-ann", "no route");
  cards[0].reinvite();
  EXPECT_EQ(invited, (std::vector<std::string>{"g1:c-ann"}));
  EXPECT_TRUE(changed.empty());
  EXPECT_EQ(toasts.size(), 1u);

  answer.failed.clear();
  answer.sent.push_back("c-ann");
  cards[0].reinvite();
  EXPECT_EQ(invited.size(), 2u);
  EXPECT_EQ(changed, (std::vector<std::string>{"g1"}));
  EXPECT_EQ(toasts.size(), 1u);
}

TEST_F(GroupMemberActionsTest, ARowFromTheMemberListTapsTheSame) {
  GroupMemberRow row;
  row.identity = "acct-bo";
  row.title = "Bo";
  actions.Tap(row, "g1", MemberRole::Owner, /*is_self=*/false);
  EXPECT_EQ(pages, (std::vector<std::string>{"member:acct-bo"}));
  ASSERT_EQ(cards.size(), 1u);
  actions.Tap(row, "g1", MemberRole::Owner, /*is_self=*/true);
  EXPECT_EQ(pages.size(), 1u) << "our own row does nothing";
}

} // namespace
} // namespace pp::dude::present
