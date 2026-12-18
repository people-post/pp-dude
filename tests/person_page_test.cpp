// A person opened from where the user is (a chat's title or a sender, a group's info page, its member list, a card): on
// phones their page is pushed over it — no tab or chat changes, its back returns there — and a person's page pushed over
// another's keeps each one's own person: the back shows the first again. The desktop keeps its pane.
#include "present/contacts/ContactsController.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <functional>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace pbr {
namespace {

std::string ReadAsset(const std::string& relative) {
  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

/** The shell's pushed pages, as ShellHost keeps them: a pop tells the contact page's owner (Application's hook). */
struct FakeShell {
  LayoutMode layout = LayoutMode::Compact;
  ContactsController* contacts = nullptr;
  std::vector<std::pair<int, std::string>> pages;
  std::vector<PaneSpec> layers;
  std::vector<std::string> primary;
  int next_id = 1;
  int tab_changes = 0;

  std::vector<std::string> Keys() const {
    std::vector<std::string> keys;
    for (const auto& [id, key] : pages) {
      keys.push_back(key);
    }
    return keys;
  }

  void Pop() {
    if (pages.empty()) {
      return;
    }
    const auto [id, key] = pages.back();
    pages.pop_back();
    if (key != "contact_detail" || !contacts) {
      return;
    }
    contacts->OnDetailPagePopped(id);
    // The shell names the top-most contact page left (ShellHost::NotifyPagesShown).
    for (auto it = pages.rbegin(); it != pages.rend(); ++it) {
      if (it->second == key) {
        contacts->OnDetailPageShown(it->first);
        break;
      }
    }
  }

  ShellNavigationPorts Ports() {
    ShellNavigationPorts ports;
    ports.snapshot = [this]() {
      ShellChromeSnapshot snap;
      snap.layout_mode = layout;
      snap.touch_platform = layout == LayoutMode::Compact;
      snap.contacts_tab = layout != LayoutMode::Compact;
      snap.top_page_key = pages.empty() ? "" : pages.back().second;
      snap.nav_tab = NavTab::Sessions;
      snap.contact_detail_transient = !pages.empty() && pages.back().second == "contact_detail";
      return snap;
    };
    ports.push_layer = [this](const PaneSpec& spec) {
      layers.push_back(spec);
      return static_cast<int>(layers.size());
    };
    ports.push_transient = [this](const PaneSpec& spec) {
      pages.emplace_back(next_id, spec.key);
      return next_id++;
    };
    ports.push_page = ports.push_transient;
    ports.show_page = [this](const PaneSpec& spec) { // ShellHost::ShowPage: beside the list on wide, else pushed
      if (layout == LayoutMode::Compact) {
        pages.emplace_back(next_id, spec.key);
        return next_id++;
      }
      primary.push_back(spec.key);
      return next_id++;
    };
    ports.open_contacts = [this]() { // ShellHost::OpenContacts: the tab on wide, the list's page on a phone
      if (layout != LayoutMode::Compact) {
        ++tab_changes;
        return 0;
      }
      if (!pages.empty() && pages.back().second == "contacts") {
        return 0;
      }
      pages.emplace_back(next_id, "contacts");
      return next_id++;
    };
    ports.pop_transient = [this]() { Pop(); };
    ports.has_transient = [this](const int id) {
      return std::any_of(pages.begin(), pages.end(), [id](const auto& page) { return page.first == id; });
    };
    ports.close_transient = [this](const int id) {
      if (!std::any_of(pages.begin(), pages.end(), [id](const auto& page) { return page.first == id; })) {
        return;
      }
      while (!pages.empty()) {
        const bool last = pages.back().first == id;
        Pop();
        if (last) {
          return;
        }
      }
    };
    ports.pop_all_transients = [this]() {
      while (!pages.empty()) {
        Pop();
      }
    };
    ports.set_primary_pane = [this](const std::string& key) { primary.push_back(key); };
    ports.clear_primary_pane = []() {};
    ports.select_nav_tab = [this](NavTab) { ++tab_changes; };
    return ports;
  }
};

class PersonPageTest : public ::testing::Test {
protected:
  void SetUp() override {
    shell.contacts = &controller;
    controller.BindShellNavigation(shell.Ports());
  }

  std::string Shown() const { return controller.Selected().member_account.c_str(); }

  static GroupAdminCard RemovableCard(std::function<void(std::function<void()>)> remove) {
    GroupAdminCard card;
    card.role_text = "Member";
    card.can_remove = true;
    card.remove = std::move(remove);
    return card;
  }

  FakeShell shell;
  ContactsController controller;
};

TEST_F(PersonPageTest, AMemberIsPushedOverWhereTheUserIsAndNothingUnderItMoves) {
  controller.OnPushMember("acct:ann", "Ann", "");
  EXPECT_EQ(shell.Keys(), (std::vector<std::string>{"contact_detail"}));
  EXPECT_TRUE(shell.layers.empty()) << "a page, not a sheet";
  EXPECT_TRUE(controller.DetailPageOpen());
  EXPECT_EQ(Shown(), "acct:ann");
  EXPECT_TRUE(shell.primary.empty());
  EXPECT_EQ(shell.tab_changes, 0) << "the tab stays";
}

TEST_F(PersonPageTest, APersonFromAPersonsPageIsPushedOverItAndTheBackShowsTheFirstAgain) {
  controller.OnPushMember("acct:ann", "Ann", "");
  controller.SetGroupAdminCard(RemovableCard([](std::function<void()>) {}));
  ASSERT_TRUE(controller.GroupAdminShown());

  shell.pages.emplace_back(shell.next_id++, "group_info"); // say Ann's page led to a group, and the group to Bo
  controller.OnPushMember("acct:bo", "Bo", "");
  EXPECT_EQ(shell.Keys(), (std::vector<std::string>{"contact_detail", "group_info", "contact_detail"}));
  EXPECT_EQ(Shown(), "acct:bo");
  EXPECT_FALSE(controller.GroupAdminShown()) << "Ann's card is not Bo's";

  shell.Pop(); // Bo's back
  EXPECT_EQ(Shown(), "acct:ann") << "the page under shows its own person again";
  EXPECT_TRUE(controller.GroupAdminShown()) << "with its card";
  EXPECT_TRUE(controller.DetailPageOpen());

  shell.Pop(); // the group's back
  shell.Pop(); // Ann's back
  EXPECT_FALSE(controller.DetailPageOpen());
  EXPECT_EQ(Shown(), "");
  EXPECT_FALSE(controller.GroupAdminShown());
}

TEST_F(PersonPageTest, PoppedByItsBackThePageIsForgottenAndOpensAgainAsANewOne) {
  controller.OnPushMember("acct:ann", "Ann", "");
  shell.Pop(); // its back, the edge swipe or the system back
  EXPECT_FALSE(controller.DetailPageOpen());
  controller.OnPushMember("acct:ann", "Ann", "");
  EXPECT_EQ(shell.Keys(), (std::vector<std::string>{"contact_detail"})) << "pushed again, nothing left over";
}

// New chat's "Add contact" on a phone opens the full-screen page even when the Contacts tab was never shown (the
// device opened the old paste-an-ID prompt: the controller's layout flag only followed the Contacts tab).
TEST_F(PersonPageTest, AddContactFromChatsOnAPhoneOpensTheAddContactPage) {
  controller.OnAddContact();
  EXPECT_EQ(shell.Keys(), (std::vector<std::string>{"add_contact"}));
  EXPECT_TRUE(shell.layers.empty()) << "a page, not a sheet or the prompt";
  controller.OnAddContactDismissed();
}

// A person tapped in a chat or a group is a page over it in every layout (adaptive-layout AL004): the wide chat stays
// where it was, under the page.
TEST_F(PersonPageTest, ThePersonsPageIsPushedInEveryLayout) {
  shell.layout = LayoutMode::Expanded;
  controller.OnPushMember("acct:ann", "Ann", "");
  ASSERT_EQ(shell.pages.size(), 1u);
  EXPECT_EQ(shell.pages.back().second, "contact_detail");
  EXPECT_TRUE(controller.DetailPageOpen());
  EXPECT_TRUE(shell.primary.empty()) << "the chat's pane is not replaced";
}

TEST_F(PersonPageTest, ThePageHasNoSheetTitleRow) {
  // A pushed page's bar has only the back arrow; the wide pane has its own header.
  for (const char* view : {"views/contact_detail.rml", "views/contact_detail_wide.rml"}) {
    const std::string rml = ReadAsset(view);
    EXPECT_EQ(rml.find("sheet-header"), std::string::npos) << view;
  }
  const std::string rml = ReadAsset("views/contact_detail.rml");
  // A member who is not a contact: Add contact always; Message only when it can be sent, else a grey line.
  EXPECT_NE(rml.find("data-event-click=\"add_member_contact()\""), std::string::npos);
  EXPECT_NE(rml.find("data-if=\"!selected.can_message\">{{i18n:contacts.cant_message_yet}}"), std::string::npos);
}

// Kenneth 2026-11-04 (ui-mockups/09-sheets-unify ③): the owner, like everyone, gets the person's page; from that group
// it has a "Group admin" card at the bottom. Remove asks first (the picker's confirm), then the page closes and the
// pages under it stay.
TEST_F(PersonPageTest, TheOwnersAdminCardShowsOnThatPersonsPageAndRemoveClosesIt) {
  shell.pages.emplace_back(shell.next_id++, "people_picker"); // the member list under it
  controller.OnPushMember("acct:ann", "Ann", "");
  ASSERT_TRUE(controller.DetailPageOpen());
  EXPECT_FALSE(controller.GroupAdminShown()) << "nobody's page has the card by itself";

  int reinvited = 0;
  std::function<void()> confirm_then_done;
  GroupAdminCard card;
  card.can_reinvite = true;
  card.reinvite_note = "Not joined yet";
  card.reinvite = [&reinvited]() { ++reinvited; };
  card.can_remove = true;
  card.remove = [&confirm_then_done](std::function<void()> done) { confirm_then_done = std::move(done); };
  controller.SetGroupAdminCard(card);
  EXPECT_TRUE(controller.GroupAdminShown());

  controller.OnGroupAdminReinvite();
  EXPECT_EQ(reinvited, 1);
  EXPECT_TRUE(controller.DetailPageOpen()) << "re-inviting keeps the page";

  controller.OnGroupAdminRemove();
  ASSERT_TRUE(confirm_then_done) << "asks first";
  EXPECT_TRUE(controller.DetailPageOpen());
  confirm_then_done(); // confirmed and removed
  EXPECT_FALSE(controller.DetailPageOpen());
  EXPECT_FALSE(controller.GroupAdminShown());
  EXPECT_EQ(shell.Keys(), (std::vector<std::string>{"people_picker"})) << "only the person's page closes";
}

TEST_F(PersonPageTest, ARemoveConfirmedAfterThePageWasLeftClosesNothingElse) {
  shell.pages.emplace_back(shell.next_id++, "people_picker");
  controller.OnPushMember("acct:ann", "Ann", "");
  std::function<void()> confirm_then_done;
  controller.SetGroupAdminCard(RemovableCard([&](std::function<void()> done) { confirm_then_done = std::move(done); }));
  controller.OnGroupAdminRemove();
  shell.Pop(); // the user went back while the confirm was up
  ASSERT_TRUE(confirm_then_done);
  confirm_then_done();
  EXPECT_EQ(shell.Keys(), (std::vector<std::string>{"people_picker"}));
}

TEST_F(PersonPageTest, OpeningAnotherPersonDropsTheAdminCard) {
  controller.OnPushMember("acct:ann", "Ann", "");
  controller.SetGroupAdminCard(RemovableCard([](std::function<void()>) {}));
  ASSERT_TRUE(controller.GroupAdminShown());
  controller.OnPushMember("acct:bo", "Bo", ""); // not from the owner's tap: no card
  EXPECT_FALSE(controller.GroupAdminShown());
}

// Kenneth 2026-11-06: the group actions left the bottom of the page; a member's page opened from a group has an
// "In this group" card under the name (role, who added them), and a "Manage…" row only for who may manage.
TEST(PersonPageViewTest, TheInThisGroupCardSitsUnderTheNameAndManageIsOnlyForWhoMayManage) {
  const std::string rml = ReadAsset("views/contact_detail.rml");
  const size_t card = rml.find("data-if=\"group_role_shown\"");
  ASSERT_NE(card, std::string::npos);
  EXPECT_LT(rml.find("{{selected.title}}"), card) << "under the name card";
  EXPECT_LT(card, rml.find("data-event-click=\"start_chat()\""));
  EXPECT_NE(rml.find("{{group_role_text}}"), std::string::npos);
  EXPECT_NE(rml.find("{{i18n:contacts.group_in_group}}"), std::string::npos);
  const size_t manage = rml.find("data-if=\"admin_shown\" data-event-click=\"admin_menu()\"");
  ASSERT_NE(manage, std::string::npos) << "the Manage row only when the viewer may manage";
  EXPECT_GT(manage, card);
  EXPECT_NE(rml.find("{{i18n:contacts.group_manage}}"), std::string::npos);
  // Nothing of the group actions is left as rows on the page.
  EXPECT_EQ(rml.find("data-event-click=\"admin_remove()\""), std::string::npos);
  EXPECT_EQ(rml.find("data-event-click=\"admin_set_admin()\""), std::string::npos);
  EXPECT_EQ(rml.find("data-event-click=\"admin_reinvite()\""), std::string::npos);
}

TEST_F(PersonPageTest, ARoleCardShowsForAnyGroupMemberButManageOnlyWithActions) {
  controller.OnPushMember("acct:ann", "Ann", "");
  EXPECT_FALSE(controller.GroupRoleShown()) << "not from a group: no card";
  GroupAdminCard card;
  card.role_text = "Member · Added by Bo";
  controller.SetGroupAdminCard(card);
  EXPECT_TRUE(controller.GroupRoleShown());
  EXPECT_FALSE(controller.GroupAdminShown()) << "a plain member's viewer cannot manage";
  EXPECT_TRUE(controller.GroupAdminActions().empty());
  controller.OnPushMember("acct:bo", "Bo", "");
  EXPECT_FALSE(controller.GroupRoleShown());
}

TEST_F(PersonPageTest, TheManageSheetListsTheActionsInOrderWithRemoveLastAndRed) {
  controller.OnPushMember("acct:ann", "Ann", "");
  GroupAdminCard card;
  card.role_text = "Member";
  card.can_set_admin = true;
  card.set_admin = []() {};
  card.can_remove = true;
  card.remove = [](std::function<void()>) {};
  card.reinvite_removed_label = "Re-invite everyone Ann removed…";
  card.reinvite_removed = []() {};
  card.remove_added_label = "Remove everyone Ann added…";
  card.remove_added = []() {};
  controller.SetGroupAdminCard(card);
  ASSERT_TRUE(controller.GroupAdminShown());
  const auto actions = controller.GroupAdminActions();
  ASSERT_EQ(actions.size(), 4u);
  EXPECT_EQ(actions[0].id, "admin_set_admin");
  EXPECT_EQ(actions[1].id, "admin_reinvite_removed");
  EXPECT_EQ(actions[2].id, "admin_remove_added");
  EXPECT_EQ(actions[3].id, "admin_remove");
  EXPECT_FALSE(actions[0].danger);
  EXPECT_FALSE(actions[1].danger);
  EXPECT_TRUE(actions[3].danger);
}

} // namespace
} // namespace pbr
