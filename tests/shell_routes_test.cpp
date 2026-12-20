// The shell's routes (projects/adaptive-layout AL006): a feature says where it goes (a chat on a tab, a list pick, a
// page over what shows, the contacts list) and the shell shows it the way the layout does. The snapshot says what
// shows, so features stop asking which layout it is.

#include "view/shell/ShellHost.h"
#include "view/shell/ShellNavigationPorts.h"
#include "view/ShellLayout.h"
#include "view/ShellTypes.h"

#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace pbr;

// RequestSyncLayout queues a UI task that holds the host; the UI queue is not run here, so the hosts made here live
// until the process ends (a freed one would leave that task dangling), kept reachable so leak checkers stay quiet.
ShellHost& Host(const ColumnLayout mode, const NavTab tab) {
  static std::vector<std::unique_ptr<ShellHost>> hosts;
  ShellHost& host = *hosts.emplace_back(std::make_unique<ShellHost>());
  host.State().column_layout = mode;
  host.State().rail = host.State().column_layout == ColumnLayout::Split;
  ShellLayout::SyncColumnLayoutString(host.State());
  host.SelectNavTab(tab);
  host.RegisterPane({.key = "home", .rml_path = "views/home.rml"});
  host.RegisterPane({.key = "chat", .rml_path = "views/chat.rml", .provides_composer = true});
  host.RegisterPane({.key = "contact_detail", .rml_path = "views/contact_detail.rml"});
  return host;
}

ShellChromeSnapshot Snap(ShellHost& host) {
  return ProjectShellChromeSnapshot(host.State());
}

std::string Column(ShellHost& host) {
  return ShellLayout::ColumnKey(host.State());
}

} // namespace

TEST(ShellRoutesTest, AChatOpensOnItsTabOverTheListInEveryLayout) {
  for (const ColumnLayout mode : {ColumnLayout::Stacked, ColumnLayout::Split}) {
    ShellHost& host = Host(mode, NavTab::Home);
    host.PushTransient({.key = "contact_detail"});
    host.OpenChat("t1", NavTab::Sessions);
    const ShellChromeSnapshot chrome = Snap(host);
    EXPECT_EQ(chrome.nav_tab, NavTab::Sessions);
    EXPECT_TRUE(chrome.chat_shows) << "mode " << static_cast<int>(mode);
    EXPECT_FALSE(ShellLayout::Stack(host.State()).HasPages()) << "Chats shows its list under the chat";
  }
}

TEST(ShellRoutesTest, AChatOnTheSameTabTakesThePagesOverTheListAway) {
  for (const ColumnLayout mode : {ColumnLayout::Stacked, ColumnLayout::Split}) {
    ShellHost& host = Host(mode, NavTab::Sessions);
    std::vector<std::string> popped;
    host.SetOnTransientPopped([&popped](const std::string& key, int) { popped.push_back(key); });
    host.PushTransient({.key = "group_list"});
    host.PushTransient({.key = "contact_detail"});
    host.OpenChat("t1", NavTab::Sessions);
    EXPECT_EQ(popped, (std::vector<std::string>{"contact_detail", "group_list"})) << "each owner hears it, top first";
    EXPECT_TRUE(Snap(host).chat_shows);
    host.SetOnTransientPopped(nullptr);
  }
}

TEST(ShellRoutesTest, TabsWithoutChatsOpenTheChatOnChats) {
  for (const NavTab tab : {NavTab::Me, NavTab::Contacts}) {
    ShellHost& host = Host(ColumnLayout::Split, NavTab::Me);
    host.OpenChat("t1", tab);
    EXPECT_EQ(host.State().nav_tab, NavTab::Sessions);
    EXPECT_TRUE(Snap(host).chat_shows);
  }
  ShellHost& phone = Host(ColumnLayout::Stacked, NavTab::Me);
  phone.OpenChat("t1", NavTab::Me);
  EXPECT_EQ(phone.State().nav_tab, NavTab::Sessions);
  EXPECT_EQ(ShellLayout::Stack(phone.State()).ChatThread(), "t1");
}

TEST(ShellRoutesTest, AnAiChatStaysOnHome) {
  for (const ColumnLayout mode : {ColumnLayout::Stacked, ColumnLayout::Split}) {
    ShellHost& host = Host(mode, NavTab::Sessions);
    host.OpenChat("ai", NavTab::Home);
    EXPECT_EQ(host.State().nav_tab, NavTab::Home);
    EXPECT_TRUE(Snap(host).chat_shows);
  }
}

TEST(ShellRoutesTest, TheChatDoesNotShowUnderTheCallsPictureOrOnAnotherTab) {
  ShellHost& wide = Host(ColumnLayout::Split, NavTab::Sessions);
  wide.OpenChat("t1", NavTab::Sessions);
  wide.State().call_in_progress.active = true;
  wide.State().call_picture = CallPicture::FillWindow;
  EXPECT_FALSE(Snap(wide).chat_shows) << "the picture fills the window";

  ShellHost& phone = Host(ColumnLayout::Stacked, NavTab::Sessions);
  phone.OpenChat("t1", NavTab::Sessions);
  phone.SelectNavTab(NavTab::Me);
  EXPECT_FALSE(Snap(phone).chat_shows) << "Chats keeps it, Settings shows";
}

TEST(ShellRoutesTest, APickShowsBesideTheListOnTheWideLayoutAndOverItOnThePhone) {
  ShellHost& phone = Host(ColumnLayout::Stacked, NavTab::Sessions);
  phone.OpenContacts();
  const int on_phone = phone.ShowPage({.key = "contact_detail"});
  EXPECT_TRUE(phone.HasTransient(on_phone));
  EXPECT_EQ(ShellLayout::Stack(phone.State()).TopPage()->id, on_phone) << "pushed over the list";
  EXPECT_TRUE(Snap(phone).PageShows("contact_detail"));

  ShellHost& wide = Host(ColumnLayout::Split, NavTab::Contacts);
  std::vector<int> popped;
  wide.SetOnTransientPopped([&popped](const std::string&, const int id) { popped.push_back(id); });
  const int first = wide.ShowPage({.key = "contact_detail"});
  EXPECT_EQ(Column(wide), "contact_detail") << "beside the list";
  EXPECT_EQ(ShellLayout::Stack(wide.State()).PageCount(), 1u) << "the column holds the pick alone";
  EXPECT_FALSE(ShellLayout::ColumnBackShown(wide.State())) << "the list is beside it: no back";
  EXPECT_TRUE(wide.HasTransient(first));
  EXPECT_TRUE(wide.TransientOnShownStack(first));
  EXPECT_TRUE(Snap(wide).PageShows("contact_detail"));

  const int second = wide.ShowPage({.key = "contact_detail"});
  EXPECT_NE(first, second);
  EXPECT_EQ(popped, std::vector<int>{first}) << "another pick takes the earlier one's place";
  EXPECT_FALSE(wide.HasTransient(first));

  wide.CloseTransient(second);
  EXPECT_EQ(popped, (std::vector<int>{first, second}));
  EXPECT_TRUE(Column(wide).empty()) << "the column's empty state";

  const int third = wide.ShowPage({.key = "contact_detail"});
  wide.SelectNavTab(NavTab::Sessions);
  EXPECT_EQ(popped.back(), second) << "a tab switch keeps the tab's stack (AL002)";
  EXPECT_TRUE(wide.HasTransient(third));
  wide.SelectNavTab(NavTab::Contacts);
  EXPECT_EQ(Column(wide), "contact_detail") << "shown again with its tab";
  wide.SetOnTransientPopped(nullptr);
}

TEST(ShellRoutesTest, AWidePagePushedOverAPickHasItsBack) {
  ShellHost& wide = Host(ColumnLayout::Split, NavTab::Sessions);
  wide.OpenChat("t1", NavTab::Sessions);
  const int id = wide.PushTransient({.key = "group_list"});
  EXPECT_EQ(ShellLayout::Stack(wide.State()).TopPage()->id, id);
  EXPECT_EQ(Column(wide), "group_list") << "in the detail column, over the chat";
  EXPECT_TRUE(ShellLayout::ColumnBackShown(wide.State()));
  EXPECT_TRUE(wide.HandleDismiss());
  EXPECT_EQ(Column(wide), "chat") << "its back shows the chat again";
}

TEST(ShellRoutesTest, ContactsIsItsTabWhereTheTabsHaveOneElseAPushedPage) {
  ShellHost& wide = Host(ColumnLayout::Split, NavTab::Sessions);
  EXPECT_TRUE(Snap(wide).TabShown(NavTab::Contacts));
  EXPECT_EQ(wide.OpenContacts(), 0);
  EXPECT_EQ(wide.State().nav_tab, NavTab::Contacts);

  ShellHost& phone = Host(ColumnLayout::Stacked, NavTab::Sessions);
  EXPECT_FALSE(Snap(phone).TabShown(NavTab::Contacts));
  EXPECT_TRUE(Snap(phone).TabShown(NavTab::Me));
  const int page = phone.OpenContacts();
  EXPECT_NE(page, 0);
  EXPECT_EQ(phone.State().nav_tab, NavTab::Sessions);
  const PaneState* top = ShellLayout::Stack(phone.State()).TopPage();
  ASSERT_NE(top, nullptr);
  EXPECT_EQ(top->id, page);
  EXPECT_FALSE(ShellLayout::TabBarShown(phone.State())) << "a pushed page has no tab bar";
  EXPECT_EQ(phone.OpenContacts(), 0) << "already on top";
}

TEST(ShellRoutesTest, ASettingsSectionShowsInTheWidePaneAndGoesWithIt) {
  ShellHost& wide = Host(ColumnLayout::Split, NavTab::Me);
  std::vector<std::string> popped;
  wide.SetOnTransientPopped([&popped](const std::string& key, int) { popped.push_back(key); });
  wide.ShowPage({.key = "settings_section"});
  EXPECT_EQ(Column(wide), "settings_section");
  EXPECT_TRUE(Snap(wide).PageShows("settings_section"));
  EXPECT_TRUE(wide.HandleDismiss()) << "Escape goes back to the list";
  EXPECT_EQ(popped, (std::vector<std::string>{"settings_section"})) << "its owner hears it go";
  EXPECT_TRUE(Column(wide).empty());

  const int section = wide.ShowPage({.key = "settings_section"});
  wide.CloseTransient(section);
  EXPECT_TRUE(Column(wide).empty());
  wide.SetOnTransientPopped(nullptr);

  ShellHost& phone = Host(ColumnLayout::Stacked, NavTab::Me);
  phone.ShowPage({.key = "settings_section"});
  EXPECT_TRUE(Snap(phone).primary_pane_key.empty()) << "the phone pushes it over the settings home";
  EXPECT_EQ(Snap(phone).top_page_key, "settings_section");
}

TEST(ShellRoutesTest, WhatTheLayoutShowsIsInTheSnapshot) {
  const ShellChromeSnapshot phone = Snap(Host(ColumnLayout::Stacked, NavTab::Home));
  EXPECT_TRUE(phone.home_shows_widgets);
  EXPECT_FALSE(phone.side_panel_fits);
  const ShellChromeSnapshot wide = Snap(Host(ColumnLayout::Split, NavTab::Home));
  EXPECT_FALSE(wide.home_shows_widgets) << "the centred composer";
  EXPECT_TRUE(wide.side_panel_fits);
}

// A chat opened from Settings shows on Chats; Me keeps its section for the way back, as every tab keeps its stack
// (AL002). Only a reset of the profile empties the stacks, and then each page's owner hears it go, top first.
TEST(ShellRoutesTest, ASettingsSectionStaysOnMeAndOnlyAResetPopsIt) {
  for (const ColumnLayout mode : {ColumnLayout::Stacked, ColumnLayout::Split}) {
    ShellHost& host = Host(mode, NavTab::Me);
    std::vector<std::string> popped;
    host.SetOnTransientPopped([&popped](const std::string& key, int) { popped.push_back(key); });
    host.ShowPage({.key = "settings_section"});
    host.PushTransient({.key = "settings_page"});
    host.OpenChat("t1", NavTab::Sessions);
    EXPECT_TRUE(popped.empty());
    EXPECT_EQ(ShellLayout::StackOf(host.State(), NavTab::Me).PageCount(), 2u);
    EXPECT_TRUE(Snap(host).chat_shows);
    host.ClearTabContext();
    EXPECT_EQ(popped, (std::vector<std::string>{"settings_page", "settings_section"})) << "top first";
    EXPECT_FALSE(ShellLayout::StackOf(host.State(), NavTab::Me).HasPages());
    host.SetOnTransientPopped(nullptr);
  }
}
