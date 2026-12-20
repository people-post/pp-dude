// projects/nav-stacks nv1: one stack per tab holds the chat and the pushed pages in the order they were opened; back
// takes the top entry off, whatever its kind.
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

TEST(NavStackTest, ThePageUnderIsTheNextPageDown) {
  NavStack stack;
  stack.OpenChat();
  stack.PushPage(Page("group_info", 1));
  EXPECT_EQ(stack.PageUnderTopPage(), nullptr) << "the chat is under the first page";
  stack.PushPage(Page("contact_detail", 2));
  ASSERT_NE(stack.PageUnderTopPage(), nullptr);
  EXPECT_EQ(stack.PageUnderTopPage()->id, 1);
  EXPECT_EQ(stack.TopPage()->id, 2);
  EXPECT_EQ(stack.PageCount(), 2u);
  EXPECT_TRUE(stack.HasPage(1));
  EXPECT_FALSE(stack.HasPage(3));
}

TEST(NavStackTest, PopPageTakesTheTopPageOffAndLeavesTheChat) {
  NavStack stack;
  stack.OpenChat();
  stack.PushPage(Page("settings_section", 1));
  stack.PushPage(Page("settings_page", 2));
  std::optional<PaneState> popped = stack.PopPage();
  ASSERT_TRUE(popped);
  EXPECT_EQ(popped->id, 2) << "the page over the section first";
  popped = stack.PopPage();
  ASSERT_TRUE(popped);
  EXPECT_EQ(popped->id, 1);
  EXPECT_FALSE(stack.PopPage());
  EXPECT_TRUE(stack.HasChat());
}

TEST(NavStackTest, EachTabHasItsOwnStackAndOnlyHomeAndChatsHoldAChat) {
  ShellState state;
  state.column_layout = ColumnLayout::Stacked;
  state.rail = false;
  state.nav_tab = NavTab::Sessions;
  ShellLayout::Stack(state).OpenChat();
  EXPECT_TRUE(ShellLayout::ChatOpen(state));

  state.nav_tab = NavTab::Me;
  EXPECT_FALSE(ShellLayout::ChatOpen(state)) << "Settings' stack has no chat";
  ShellLayout::Stack(state).PushPage(Page("blocked_people", 1));
  EXPECT_FALSE(ShellLayout::StackOf(state, NavTab::Sessions).HasPages()) << "the page is Settings'";
  EXPECT_TRUE(ShellLayout::TabHoldsChats(NavTab::Home));
  EXPECT_TRUE(ShellLayout::TabHoldsChats(NavTab::Sessions));
  EXPECT_FALSE(ShellLayout::TabHoldsChats(NavTab::Me)) << "projects/nav-stacks NV007";

  state.column_layout = ColumnLayout::Split;
  state.rail = true;
  state.nav_tab = NavTab::Sessions;
  EXPECT_FALSE(ShellLayout::ChatOpen(state)) << "the wide layout's chat is a pane";
}

} // namespace
} // namespace pp::dude::view
