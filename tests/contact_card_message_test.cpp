// "Message" on a contact's card opens the chat where the user can see it: the card (a full-screen page on phones) and the
// pages under it (Add contact, New chat) go, or the chat opens underneath and the button looks dead.
#include "common/runtime/AppRuntime.h"
#include "i18n/LocalizationService.h"
#include "present/contacts/ContactsController.h"
#include "view/ShellLayout.h"
#include "view/shell/ShellHost.h"
#include "view/shell/ShellHostPorts.h"
#include "core/directory/DirectoryWords.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace pbr {
namespace {

/** A real shell on a phone's Chats tab. RequestSyncLayout queues a UI task that holds the host, so the hosts made here
 *  live until the process ends (as in shell_routes_test.cpp). */
ShellHost& PhoneShell() {
  static std::vector<std::unique_ptr<ShellHost>> hosts;
  ShellHost& host = *hosts.emplace_back(std::make_unique<ShellHost>());
  host.State().column_layout = ColumnLayout::Stacked;
  host.State().rail = false;
  ShellLayout::SyncColumnLayoutString(host.State());
  host.SelectNavTab(NavTab::Sessions);
  host.RegisterPane({.key = "chat", .rml_path = "views/chat.rml", .provides_composer = true});
  return host;
}

class ContactCardMessageTest : public ::testing::Test {
protected:
  void SetUp() override {
    ContactsController::InstallInstance(controller_);
    AppRuntime::Initialize(AppRuntimeConfig{});
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");

    ShellNavigationPorts nav;
    nav.snapshot = [this]() {
      ShellChromeSnapshot chrome;
      chrome.column_layout = ColumnLayout::Stacked;
      chrome.touch_platform = true; // a phone
      chrome.top_page_key = pages_.empty() ? "" : pages_.back();
      chrome.contact_detail_transient =
          std::find(pages_.begin(), pages_.end(), std::string("contact_detail")) != pages_.end();
      return chrome;
    };
    nav.push_transient = [this](const PaneSpec& spec) {
      pages_.push_back(spec.key);
      return static_cast<int>(pages_.size());
    };
    nav.push_page = nav.push_transient;
    nav.show_page = nav.push_transient; // a phone pushes a pick
    nav.open_contacts = [this]() {      // a phone: the list's page (ShellHost::OpenContacts)
      if (!pages_.empty() && pages_.back() == "contacts") {
        return 0;
      }
      pages_.push_back("contacts");
      return static_cast<int>(pages_.size());
    };
    nav.pop_transient = [this]() {
      if (!pages_.empty()) {
        pages_.pop_back();
      }
    };
    nav.push_layer = [](const PaneSpec&) { return 1; };
    nav.select_nav_tab = [this](NavTab tab) { tab_ = tab; };
    controller_.BindShellNavigation(nav);
    // The chat controller's OnSelectThread: a person's chat opens by its route on Chats (ShellHost::OpenChat), which
    // takes the pages over that tab's list with it.
    ChatSessionPorts chat;
    chat.select_thread = [this](const std::string& thread_id) {
      chats_.push_back(thread_id);
      tab_ = NavTab::Sessions;
      pages_.clear();
      pane_ = "chat";
    };
    controller_.BindChatPorts(chat);

    MessagingContactsPorts ports;
    ports.snapshot = []() {
      MessagingView view;
      view.initialized = true;
      return view;
    };
    store_.push_back(MakeContact("c-ann", "Ann"));
    ports.get_contact = [this](const std::string& id) -> Roe<std::optional<Contact>> {
      for (const Contact& contact : store_) {
        if (contact.id == id) {
          return std::optional<Contact>{contact};
        }
      }
      return std::optional<Contact>{};
    };
    ports.list_contacts = [this]() -> Roe<std::vector<Contact>> { return store_; };
    ports.add_contact_from_directory_hit = [this](const pp::core::DirectoryHit&) -> Roe<Contact> {
      store_.push_back(MakeContact("c-bea", "Bea"));
      return store_.back();
    };
    ports.find_or_create_direct_thread = [this](const std::string& id, ThreadChannel) -> Roe<Thread> {
      opened_.push_back(id);
      Thread thread;
      thread.id = "thread-of-" + id;
      return thread;
    };
    controller_.BindContactsPorts(ports);
    controller_.OnNavTabActivated(); // reads the layout mode: a phone
  }
  void TearDown() override {
    controller_.OnAddContactDismissed();
    controller_.BindContactsPorts({});
    controller_.BindChatPorts({});
    controller_.BindShellNavigation({});
    AppRuntime::Shutdown();
    ContactsController::ClearInstance();
  }

  static Contact MakeContact(const std::string& id, const std::string& name) {
    Contact contact;
    contact.id = id;
    contact.display_name = name;
    contact.remote.ids = {{pp::core::ContactIdKind::Account, "account:" + id, true}};
    SyncContactMirrors(contact);
    return contact;
  }

  ContactsController controller_;
  std::vector<Contact> store_;
  std::vector<std::string> pages_; // the shell's transient pages, top last
  std::vector<std::string> opened_;
  std::vector<std::string> chats_; // the chats asked to open (select_thread)
  NavTab tab_ = NavTab::Contacts;
  std::string pane_;
};

TEST_F(ContactCardMessageTest, MessageOnTheCardClosesTheCardAndTheNewChatPageUnderIt) {
  controller_.OpenNewChatPage();
  controller_.OnSelectContact("c-ann"); // a search result's card, full screen over New chat
  ASSERT_EQ(pages_, (std::vector<std::string>{"new_chat", "contact_detail"}));

  controller_.MessageContact("c-ann");

  EXPECT_EQ(opened_, std::vector<std::string>{"c-ann"});
  EXPECT_EQ(chats_, std::vector<std::string>{"thread-of-c-ann"}) << "the chat opens by its route";
  EXPECT_TRUE(pages_.empty()) << "nothing is left over the chat";
  EXPECT_EQ(tab_, NavTab::Sessions);
  EXPECT_EQ(pane_, "chat");
}

TEST_F(ContactCardMessageTest, MessageOnTheCardAlsoClosesAnAddContactPageUnderIt) {
  controller_.OpenAddContactPage();
  controller_.OnSelectContact("c-ann");
  ASSERT_EQ(pages_, (std::vector<std::string>{"add_contact", "contact_detail"}));

  controller_.MessageContact("c-ann");

  EXPECT_TRUE(pages_.empty());
  EXPECT_FALSE(controller_.AddContactPageOpen());
}

// The phone's Chats tab is the active one and nothing ticks or switches tabs: the New chat list under the card must
// already show a person added from the Add contact page.
TEST_F(ContactCardMessageTest, ANewContactShowsInTheNewChatListAtOnceWithoutClosingAnyPage) {
  controller_.OpenNewChatPage();
  ASSERT_EQ(controller_.NewChatRowIds(), std::vector<std::string>{"c-ann"});

  controller_.AddContactFromHit(pp::core::DirectoryHit{});

  const std::vector<std::string> ids = controller_.NewChatRowIds();
  EXPECT_NE(std::find(ids.begin(), ids.end(), "c-bea"), ids.end()) << "the list behind the card is already right";
  EXPECT_EQ(pages_, (std::vector<std::string>{"new_chat", "contact_detail"})) << "no page was closed to get it";
}

// The real shell on a phone: "Message" on a card over New chat leaves the chat on the Chats stack, over its list, and
// nothing over it (the chat page used to be left closed, so the person landed on the list).
TEST_F(ContactCardMessageTest, OnAPhoneMessageLeavesTheChatOnTheChatsStack) {
  ShellHost& shell = PhoneShell();
  ShellNavigationPorts nav = MakeShellNavigationPorts(shell);
  controller_.BindShellNavigation(nav);
  ChatSessionPorts chat;
  chat.select_thread = [&nav](const std::string& thread_id) { // ChatController::OnSelectThread's route
    nav.open_chat(thread_id, NavTab::Sessions);
  };
  controller_.BindChatPorts(chat);

  controller_.OpenNewChatPage();
  controller_.OnSelectContact("c-ann");
  ASSERT_TRUE(ShellLayout::Stack(shell.State()).HasPages()) << "the card over New chat";

  controller_.MessageContact("c-ann");

  const NavStack& chats = ShellLayout::Stack(shell.State());
  EXPECT_EQ(shell.State().nav_tab, NavTab::Sessions);
  EXPECT_EQ(chats.ChatThread(), "thread-of-c-ann") << "the chat entry is on the Chats stack";
  EXPECT_FALSE(chats.HasPages()) << "nothing is left over the chat";
  EXPECT_TRUE(ProjectShellChromeSnapshot(shell.State()).chat_shows);
  controller_.BindShellNavigation({});
}

} // namespace
} // namespace pbr
