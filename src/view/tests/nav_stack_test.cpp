// projects/nav-stacks nv1: one stack per tab holds the chat, the pushed pages and the settings sections in the order they
// were opened; back takes the top entry off, whatever its kind.
#include "view/ShellLayout.h"
#include "view/ShellTypes.h"

#include <gtest/gtest.h>

#include <string>
#include "view/types/Names.h"

namespace pp::dude::view {
namespace {

PaneState Page(const char* key, const int id) {
  PaneState page;
  page.spec.key = key;
  page.id = id;
  return page;
}

TEST(NavStackTest, TheChatGoesUnderThePagesAndOnlyOnce) {
  NavStack stack;
  stack.PushPage(Page("contact_detail", 1));
  EXPECT_TRUE(stack.OpenChat());
  EXPECT_FALSE(stack.OpenChat()) << "one chat per stack";
  ASSERT_EQ(stack.Entries().size(), 2u);
  EXPECT_EQ(stack.Entries().front().kind, NavEntryKind::Chat);
  EXPECT_EQ(stack.Top()->kind, NavEntryKind::Page) << "a page pushed before the chat stays over it";
  EXPECT_TRUE(stack.CloseChat());
  EXPECT_FALSE(stack.HasChat());
  EXPECT_FALSE(stack.CloseChat());
  EXPECT_EQ(stack.PageCount(), 1u);
}

TEST(NavStackTest, ThePageUnderIsTheNextPageDownPastTheSections) {
  NavStack stack;
  stack.OpenChat();
  stack.PushPage(Page("group_info", 1));
  EXPECT_EQ(stack.PageUnderTopPage(), nullptr) << "the chat is under the first page";
  stack.PushSection("settings_subpage", {});
  stack.PushPage(Page("contact_detail", 2));
  ASSERT_NE(stack.PageUnderTopPage(), nullptr);
  EXPECT_EQ(stack.PageUnderTopPage()->id, 1);
  EXPECT_EQ(stack.TopPage()->id, 2);
  EXPECT_EQ(stack.PageCount(), 2u);
  EXPECT_TRUE(stack.HasPage(1));
  EXPECT_FALSE(stack.HasPage(3));
}

TEST(NavStackTest, APagePopsWithTheSectionsOpenedInsideIt) {
  NavStack stack;
  stack.PushSection("settings_detail", {});
  stack.PushPage(Page("settings_detail", 1));
  stack.PushSection("settings_subpage", {});
  EXPECT_EQ(stack.TopSection()->section, "settings_subpage");
  const std::optional<PaneState> popped = stack.PopPage();
  ASSERT_TRUE(popped);
  EXPECT_EQ(popped->id, 1);
  EXPECT_FALSE(stack.HasSection("settings_subpage")) << "it was drawn in the page";
  EXPECT_TRUE(stack.HasSection("settings_detail")) << "the one under the page stays";
  EXPECT_FALSE(stack.PopPage());
}

TEST(NavStackTest, ASectionPushedAgainMovesToTheTopAndOnlyTheTopOnePops) {
  NavStack stack;
  int detail = 0;
  stack.PushSection("settings_detail", [&detail]() { ++detail; });
  stack.PushSection("storage_items", {});
  stack.PushSection("settings_detail", [&detail]() { detail += 10; });
  ASSERT_EQ(stack.Entries().size(), 2u) << "one entry per id";
  EXPECT_EQ(stack.TopSection()->section, "settings_detail");
  std::optional<NavEntry> top = stack.PopSection();
  ASSERT_TRUE(top);
  top->pop_section();
  EXPECT_EQ(detail, 10) << "the latest pop";
  stack.PushPage(Page("contact_detail", 1));
  EXPECT_FALSE(stack.PopSection()) << "a page is on top";
  EXPECT_TRUE(stack.RemoveSection("storage_items"));
  EXPECT_FALSE(stack.RemoveSection("storage_items"));
  stack.PushSection("settings_subpage", {});
  stack.DropSections();
  ASSERT_EQ(stack.Entries().size(), 1u);
  EXPECT_EQ(stack.Top()->kind, NavEntryKind::Page);
}

TEST(NavStackTest, EachTabHasItsOwnStackAndAChatUnderAHiddenTabWaitsOnTheTabItCameFrom) {
  ShellState state;
  state.layout_mode = LayoutMode::Compact;
  state.nav_tab = NavTab::Sessions;
  ShellLayout::Stack(state).OpenChat();
  EXPECT_TRUE(ShellLayout::ChatOpen(state));
  EXPECT_EQ(ShellLayout::ChatTab(state), NavTab::Sessions);

  state.tab_before_hidden = NavTab::Sessions;
  state.nav_tab = NavTab::Me;
  EXPECT_FALSE(ShellLayout::ChatOpen(state)) << "Settings' stack has no chat";
  EXPECT_TRUE(ShellLayout::ChatUnderHiddenTab(state));
  EXPECT_TRUE(ShellLayout::HiddenTabHasBack(state));
  EXPECT_EQ(ShellLayout::ChatTab(state), NavTab::Sessions) << "a chat opened here waits on the Chats stack";
  ShellLayout::Stack(state).PushPage(Page("blocked_people", 1));
  EXPECT_FALSE(ShellLayout::StackOf(state, NavTab::Sessions).HasPages()) << "the page is Settings'";

  state.tab_before_hidden = NavTab::Home;
  EXPECT_FALSE(ShellLayout::ChatUnderHiddenTab(state)) << "entered from AI: no chat there";

  state.layout_mode = LayoutMode::Expanded;
  state.nav_tab = NavTab::Sessions;
  EXPECT_FALSE(ShellLayout::ChatOpen(state)) << "the wide layout's chat is a pane";
}

} // namespace
} // namespace pp::dude::view
