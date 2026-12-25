// Who the call pickers list (PeoplePickRows), from fake ports: a group call's members, guests for a call, and the
// people of a call a group is made from. Each leaves us out, honours the search and keeps the ticks.
#include "present/contacts/PeoplePickRows.h"

#include "core/directory/DirectoryWords.h"

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

Contact Person(const std::string& id, const std::string& name, const TrustLevel trust = TrustLevel::Friendly) {
  Contact contact;
  contact.id = id;
  contact.display_name = name;
  contact.trust = trust;
  contact.ids.push_back(core::ContactId{core::ContactIdKind::Account, "acct-" + id, true});
  return contact;
}

GroupRosterMember Member(const std::string& identity, const std::string& contact_id) {
  GroupRosterMember member;
  member.member_identity = identity;
  member.contact_id = contact_id;
  return member;
}

CallParticipant InCall(const std::string& identity) {
  CallParticipant participant;
  participant.call_id = "call-1";
  participant.identity = identity;
  return participant;
}

std::vector<std::string> Titles(const PickRows& rows) {
  std::vector<std::string> titles;
  for (const auto& row : rows.rows) {
    titles.push_back(row.title.c_str());
  }
  return titles;
}

class PeoplePickRowsTest : public ::testing::Test {
protected:
  PeoplePickRowsTest() {
    people = {Person("ann", "Ann"), Person("bo", "Bo"), Person("cy", "Cy"), Person("dee", "Dee", TrustLevel::Blocked)};
    contacts.snapshot = []() {
      MessagingView view;
      view.initialized = true;
      return view;
    };
    contacts.list_contacts = [this]() { return Roe<std::vector<Contact>>(people); };
    contacts.get_contact = [this](const std::string& id) {
      for (const Contact& contact : people) {
        if (contact.id == id) {
          return Roe<std::optional<Contact>>(std::optional<Contact>(contact));
        }
      }
      return Roe<std::optional<Contact>>(std::optional<Contact>());
    };
    picker.local_account_identity = []() { return std::optional<std::string>("acct-me"); };
    picker.get_thread = [](const std::string& thread_id) {
      Thread thread;
      thread.id = thread_id;
      thread.kind = ThreadKind::Group;
      thread.group_id = "g1";
      return Roe<std::optional<Thread>>(std::optional<Thread>(thread));
    };
    picker.list_group_roster = [](const std::string&) {
      return Roe<std::vector<GroupRosterMember>>(
          std::vector<GroupRosterMember>{Member("acct-me", ""), Member("acct-cy", "cy"), Member("acct-ann", "ann"),
                                         Member("acct-dee", "dee"), Member("acct-stranger", "")});
    };
    picker.find_contact_by_identity = [this](const std::string& identity, core::ContactIdKind) {
      for (const Contact& contact : people) {
        if ("acct-" + contact.id == identity) {
          return Roe<std::optional<Contact>>(std::optional<Contact>(contact));
        }
      }
      return Roe<std::optional<Contact>>(std::optional<Contact>());
    };
    picker.list_call_participants = [](const std::string&) {
      return Roe<std::vector<CallParticipant>>(
          std::vector<CallParticipant>{InCall("acct-me"), InCall("acct-bo"), InCall("acct-zed")});
    };
    picker.kept_card_nickname = [](const std::string& identity) {
      return identity == "acct-zed" ? std::string("Zed") : std::string();
    };
    call.invite_identities = [](const std::vector<std::string>&) {};
  }

  PickSources Sources() const { return {picker, contacts, call}; }

  std::vector<Contact> people;
  MessagingContactsPorts contacts;
  MessagingPeoplePickerPorts picker;
  CallActionsPorts call;
};

TEST_F(PeoplePickRowsTest, AGroupCallListsTheMembersButUsAndTheBlockedByName) {
  const PickRows rows = GroupCallRows(Sources(), "t-group", "", {"acct-cy"});
  ASSERT_EQ(rows.rows.size(), 3u);
  EXPECT_EQ(Titles(rows)[0], "Ann");
  EXPECT_EQ(Titles(rows)[1], "Cy");
  EXPECT_FALSE(rows.rows[0].selected);
  EXPECT_TRUE(rows.rows[1].selected) << "the ticks are kept";
  EXPECT_EQ(rows.identity_for_row.at("acct-cy"), "acct-cy") << "each row invites its account";

  const PickRows searched = GroupCallRows(Sources(), "t-group", "ANN", {});
  EXPECT_EQ(Titles(searched), (std::vector<std::string>{"Ann"})) << "searched by name, any case";
  EXPECT_TRUE(GroupCallRows(Sources(), "", "", {}).rows.empty()) << "no chat, no rows";
}

TEST_F(PeoplePickRowsTest, GuestsAreTheContactsNotInTheCallNorBlocked) {
  const PickRows rows = CallAddGuestRows(Sources(), "call-1", "", {"cy"});
  EXPECT_EQ(Titles(rows), (std::vector<std::string>{"Ann", "Cy"})) << "Bo is in the call, Dee is blocked";
  EXPECT_TRUE(rows.rows[1].selected);
  EXPECT_EQ(rows.identity_for_row.at("ann"), "acct-ann") << "a contact row invites the contact's account";

  call.may_add_to_call = [](const std::string& identity) { return identity != "acct-ann"; };
  EXPECT_EQ(Titles(CallAddGuestRows(Sources(), "call-1", "", {})), (std::vector<std::string>{"Cy"}))
      << "only those the group lets us bring";
}

TEST_F(PeoplePickRowsTest, MakingAGroupFromACallListsItsPeopleContactsOrNot) {
  const PickRows rows = CallMakeGroupRows(Sources(), "call-1", "", {"acct-zed"});
  EXPECT_EQ(Titles(rows), (std::vector<std::string>{"Bo", "Zed"})) << "us left out; Zed by their card's nickname";
  EXPECT_TRUE(rows.rows[1].selected);
  EXPECT_EQ(Titles(CallMakeGroupRows(Sources(), "call-1", "zed", {})), (std::vector<std::string>{"Zed"}));
  EXPECT_EQ(CallMemberName(picker, "acct-bo"), "Bo");
}

TEST_F(PeoplePickRowsTest, NothingIsListedBeforeMessagingIsUp) {
  contacts.snapshot = []() { return MessagingView{}; };
  EXPECT_TRUE(GroupCallRows(Sources(), "t-group", "", {}).rows.empty());
  EXPECT_TRUE(CallAddGuestRows(Sources(), "call-1", "", {}).rows.empty());
  EXPECT_TRUE(CallMakeGroupRows(Sources(), "call-1", "", {}).rows.empty());
}

} // namespace
} // namespace pp::dude::present
