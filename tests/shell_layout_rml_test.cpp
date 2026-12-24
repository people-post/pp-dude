#include "view/shell/ShellLayoutRml.h"
#include "view/shell/ShellFeedback.h"
#include "i18n/LocalizationService.h"
#include "view/ShellLayout.h"
#include "view/shell/Slide.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>

namespace pbr {
namespace {

bool Has(const std::string& rml, const std::string& part) {
  return rml.find(part) != std::string::npos;
}

size_t Count(const std::string& text, const std::string& part) {
  size_t n = 0;
  for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) {
    ++n;
  }
  return n;
}

std::string ReadAsset(const char* relative) {
  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

ShellState WithChatPane(const ColumnLayout mode) {
  ShellState state;
  state.column_layout = mode;
  state.rail = state.column_layout == ColumnLayout::Split;
  state.nav_tab = NavTab::Sessions;
  state.panes.push_back({.spec = {.key = "chat", .rml_path = "views/chat.rml", .provides_composer = true}, .id = 1});
  if (mode == ColumnLayout::Split) {
    ShellLayout::Stack(state).OpenChat("t1"); // the wide column shows the stack's chat
  }
  return state;
}

// The phone's chat, on the shown tab's stack.
void SetChat(ShellState& state, const bool open) {
  NavStack& stack = ShellLayout::Stack(state);
  open ? stack.OpenChat() : stack.CloseChat();
}

void PushPage(ShellState& state, PaneState page) {
  ShellLayout::Stack(state).PushPage(std::move(page));
}

void PopAllPages(ShellState& state) {
  while (ShellLayout::Stack(state).PopPage()) {
  }
}

// The owner dropped the red dot for the network reachability state (2026-11-27): Settings list rows and the
// nav rail's Me tab carry no attention dot; the status bar text is the only place the state shows.
TEST(ShellLayoutRmlTest, NoAttentionDotOnSettingsRowsOrTheMeTab) {
  const std::string settings = ReadAsset("views/settings.rml");
  const std::string rail = ReadAsset("views/nav_rail.rml");
  ASSERT_FALSE(settings.empty());
  ASSERT_FALSE(rail.empty());
  EXPECT_FALSE(Has(settings, "attention"));
  EXPECT_FALSE(Has(settings, "badge-dot"));
  EXPECT_FALSE(Has(rail, "me_attention"));
  EXPECT_TRUE(Has(rail, "nav_sessions_unread")) << "the unread badges stay";
}

TEST(ShellLayoutRmlTest, AnExpandedWindowHasTheRailTheListAndThePrimaryPane) {
  const ShellState state = WithChatPane(ColumnLayout::Split);
  const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(rml, "shell-nav-rail-mount"));
  EXPECT_TRUE(Has(rml, "shell-nav-content-mount")) << "Sessions has a list beside the chat";
  EXPECT_TRUE(Has(rml, "id=\"pane-chat\""));
  EXPECT_TRUE(Has(rml, "id=\"pane-composer-chat\"")) << "the chat pane carries the composer";
}

// Contacts and Settings in the wide layout (design step 3): the list is the left column, and with nothing picked the
// right column says what to do, as the Chats one does. Picking something replaces it.
TEST(ShellLayoutRmlTest, AWideContactsAndSettingsPageSayWhatToDoUntilSomethingIsPicked) {
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  LocalizationService::Instance().SetPreferredLanguage("en");
  for (const NavTab tab : {NavTab::Contacts, NavTab::Me}) {
    ShellState state;
    state.column_layout = ColumnLayout::Split;
    state.rail = true;
    state.nav_tab = tab;
    const std::string empty = ShellLayoutRml(state, false, "").ShellRoot();
    EXPECT_TRUE(Has(empty, "shell-nav-content-mount")) << "the list column";
    EXPECT_TRUE(Has(empty, tab == NavTab::Contacts ? "id=\"pane-body-contacts\"" : "id=\"pane-body-settings\""));
    EXPECT_TRUE(Has(empty, tab == NavTab::Contacts ? "id=\"shell-empty-contacts\"" : "id=\"shell-empty-settings\""));
    EXPECT_TRUE(Has(empty, tab == NavTab::Contacts ? "Choose a contact" : "Choose a setting"));

    state.panes.push_back({.spec = {.key = tab == NavTab::Contacts ? "contact_detail" : "settings_section",
                                    .rml_path = "views/contact_detail.rml"},
                           .id = 1});
    ShellLayout::Stack(state).PushPage({.spec = state.panes.back().spec, .id = 2, .picked = true});
    const std::string picked = ShellLayoutRml(state, false, "").ShellRoot();
    EXPECT_FALSE(Has(picked, "shell-empty-state"));
  }
}

// The wide layout's left rail keeps AI, Chats, Contacts and Settings: no scan entry (scanning is on the Contacts page and
// in Add contact, where the phone has it).
TEST(ShellLayoutRmlTest, TheRailHasTheFourSectionsAndNoScanEntry) {
  const std::string rail = ReadAsset("views/nav_rail.rml");
  for (const char* tab :
       {"select_nav_tab('home')", "select_nav_tab('sessions')", "select_nav_tab('contacts')", "select_nav_tab('me')"}) {
    EXPECT_TRUE(Has(rail, tab)) << tab;
  }
  EXPECT_FALSE(Has(rail, "open_scan_qr")) << "the rail has no scan entry";
  EXPECT_FALSE(Has(rail, "qr-code.svg"));
  EXPECT_FALSE(Has(rail, "scan.title"));
  EXPECT_TRUE(Has(ReadAsset("views/contacts.rml"), "open_scan_qr()")) << "the Contacts page keeps its scan button";
  EXPECT_TRUE(Has(ReadAsset("views/sidebar_bar.rml"), "open_scan_qr()")) << "the phone's Chats bar keeps its scan";
}

TEST(ShellLayoutRmlTest, ACompactWindowHasTheTabBarAndSettingsIsItsThirdSegment) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  SetChat(state, false);
  const std::string chats = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(chats, "id=\"shell-bottom-chrome\""));
  EXPECT_TRUE(Has(chats,
                  "<div class=\"shell-nav-rail shell-nav-rail--compact shell-nav-rail--capsule\" "
                  "id=\"shell-nav-rail-mount\">"))
      << "the three-word tab bar mounts here";
  EXPECT_FALSE(Has(chats, "shell-nav-page--no-tab-bar"));

  // Settings (Me) fills the screen above the tab bar (TODO #200), as a root page of the bar.
  state.nav_tab = NavTab::Me;
  const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(rml, "id=\"shell-bottom-chrome\""));
  EXPECT_FALSE(Has(rml, "shell-nav-page--no-tab-bar")) << "its list clears the bar";
  EXPECT_TRUE(Has(rml, "id=\"pane-body-settings\""));
  EXPECT_FALSE(Has(rml, "account-sheet"));
  EXPECT_FALSE(Has(rml, "close_account_sheet"));
}

// The views tell their widths apart by the column's class (adaptive-layout DESIGN § 4), on everything in the shell's root:
// narrow when stacked, wide when split, and the split's list column adds column--list. The same root says how the
// person points: input--pointer on a desktop computer, input--touch elsewhere, whatever the width.
TEST(ShellLayoutRmlTest, TheColumnsWidthClassIsOnEverythingTheViewsMountIn) {
  const ShellState stacked_state = WithChatPane(ColumnLayout::Stacked);
  const std::string stacked = ShellLayoutRml(stacked_state, false, "").ShellRoot();
  EXPECT_EQ(stacked.rfind("<div class=\"shell-columns column--narrow input--touch\" id=\"shell-columns\">", 0), 0u)
      << stacked;
  EXPECT_FALSE(Has(stacked, "column--wide"));
  EXPECT_FALSE(Has(stacked, "column--list"));
  const ShellState split_state = WithChatPane(ColumnLayout::Split);
  const std::string split = ShellLayoutRml(split_state, false, "").ShellRoot();
  EXPECT_EQ(split.rfind("<div class=\"shell-columns column--wide input--touch\" id=\"shell-columns\">", 0), 0u)
      << "an iPad's split is touch: " << split;
  EXPECT_TRUE(Has(split, "shell-pane shell-pane-secondary column--list"));
  EXPECT_EQ(split.substr(split.size() - 6), "</div>") << "it closes after the last mount";
  ShellState desktop_state = split_state;
  desktop_state.desktop_computer = true;
  const std::string desktop = ShellLayoutRml(desktop_state, false, "").ShellRoot();
  EXPECT_EQ(desktop.rfind("<div class=\"shell-columns column--wide input--pointer\" id=\"shell-columns\">", 0), 0u)
      << desktop;
  EXPECT_FALSE(Has(desktop, "input--touch"));
}

// The capsule and the rail are one list of tabs (adaptive-layout AL007): the capsule shows three segments, each an icon
// over its word (Home, Chats, Me; Hongwei 2026-12-17), and the rail the four tabs.
TEST(ShellLayoutRmlTest, TheCapsuleAndTheRailShareOneListOfTabs) {
  const std::string tabs = ReadAsset("views/nav_rail.rml");
  EXPECT_EQ(Count(tabs, "class=\"shell-nav-rail-inner\""), 1u) << "written once";
  EXPECT_EQ(Count(tabs, "<button class=\"shell-nav-tab\" type=\"button\""), 4u);
  for (const char* tab : {"home", "sessions", "contacts", "me"}) {
    EXPECT_EQ(Count(tabs, "select_nav_tab('" + std::string(tab) + "')"), 1u) << tab;
    EXPECT_TRUE(Has(tabs, "data-class-shell-nav-tab--active=\"nav_tab == '" + std::string(tab) + "'\"")) << tab;
  }
  EXPECT_TRUE(Has(tabs, "tab=\"contacts\" capsule=\"no\" data-if=\"rail\"")) << "Contacts: the rail's only (NV006)";
  EXPECT_EQ(Count(tabs, "capsule=\"no\" data-if"), 1u);
  EXPECT_TRUE(Has(tabs, "<div class=\"shell-nav-capsule-material\" data-if=\"!rail\">"));
  EXPECT_TRUE(Has(tabs, "<div class=\"shell-nav-pill-track\" data-if=\"!rail\">"));
  for (const char* word : {"{{i18n:nav.home}}", "{{i18n:nav.sessions}}", "{{i18n:nav.contacts}}", "{{i18n:nav.me}}"}) {
    EXPECT_TRUE(Has(tabs, word)) << word;
  }
  EXPECT_LT(tabs.find("select_nav_tab('sessions')"), tabs.find("select_nav_tab('contacts')"));
  EXPECT_LT(tabs.find("select_nav_tab('contacts')"), tabs.find("select_nav_tab('me')")) << "Me is last";
  // Each tab: a grey outline, or filled while chosen (colors-*.rcss tints it and its word the accent blue).
  for (const char* tab : {"home", "sessions", "contacts", "me"}) {
    const std::string name(tab);
    const std::string outline_icon = name == "sessions" ? "tab-chats" : name == "contacts" ? "group" : "tab-" + name;
    const std::string filled_icon = name == "sessions" ? "tab-chats-fill" : "tab-" + name + "-fill";
    const std::string outline =
        "<svg data-if=\"nav_tab != '" + name + "'\" src=\"../icons/v2/" + outline_icon + ".svg\"";
    const std::string filled = "<svg data-if=\"nav_tab == '" + name + "'\" src=\"../icons/v2/" + filled_icon + ".svg\"";
    EXPECT_TRUE(Has(tabs, outline)) << tab;
    EXPECT_TRUE(Has(tabs, filled)) << tab;
    EXPECT_LT(tabs.find(filled), tabs.find("shell-nav-tab-label", tabs.find(filled))) << tab << " above";
    EXPECT_TRUE(
        std::filesystem::exists(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / "icons/v2" / (filled_icon + ".svg")))
        << filled_icon;
  }
  const std::string colors = ReadAsset("themes/colors.rcss.tmpl");
  for (const char* rule : {".shell-nav-rail--capsule .shell-nav-tab--active {\n  color: {{accent}};",
                           ".shell-nav-rail--capsule .shell-nav-tab--active svg {\n  image-color: {{accent}};"}) {
    EXPECT_TRUE(Has(colors, rule)) << rule;
  }
  EXPECT_TRUE(Has(tabs, "nav_sessions_unread > 0")) << "the Chats unread count";
  EXPECT_TRUE(Has(tabs, "data-if=\"column_layout == 'split' && !sidebar_collapsed\""))
      << "the list's fold button only beside a split column's list";
  const std::string components = ReadAsset("themes/components.rcss");
  EXPECT_TRUE(
      Has(components, ".shell-nav-rail--capsule .shell-nav-tab-icon-wrap svg {\n  width: 22dp;\n  height: 22dp;"))
      << "the capsule's icons are 22dp, the rail's 24dp";
}

// The tab bar is drawn on the two tabs' own pages only (DEV/PLAN-minimal-nav.md 目标 8).
TEST(ShellLayoutRmlTest, TheTabBarIsOnlyOnTheAiAndChatsPages) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  SetChat(state, false);
  const auto bar_drawn = [&state]() {
    return Has(ShellLayoutRml(state, false, "").ShellRoot(), "shell-bottom-chrome");
  };
  for (const NavTab tab : {NavTab::Home, NavTab::Sessions}) {
    state.nav_tab = tab;
    EXPECT_EQ(ShellLayout::CompactTabBarDp(state), ShellConfig{}.compact_nav_height_dp);
    EXPECT_TRUE(bar_drawn());
  }
  state.nav_tab = NavTab::Me; // Settings keeps the bar
  EXPECT_EQ(ShellLayout::CompactTabBarDp(state), ShellConfig{}.compact_nav_height_dp);
  EXPECT_TRUE(bar_drawn());
  state.nav_tab = NavTab::Home;
  SetChat(state, true);
  EXPECT_EQ(ShellLayout::CompactTabBarDp(state), 0.f) << "a chat open";
  EXPECT_FALSE(bar_drawn());
  SetChat(state, false);
  PaneState pushed;
  pushed.spec.key = "new_chat";
  pushed.id = 3;
  PushPage(state, pushed);
  // A pushed page has no bar: it is on each tab's first page only (NV008).
  EXPECT_EQ(ShellLayout::CompactTabBarDp(state), 0.f) << "a pushed page";
  EXPECT_FALSE(bar_drawn());
  PopAllPages(state);
  state.column_layout = ColumnLayout::Split;
  state.rail = true;
  EXPECT_EQ(ShellLayout::CompactTabBarDp(state), 0.f) << "the desktop has its rail";
  EXPECT_EQ(ShellConfig{}.compact_nav_height_dp, 66.f);
}

// The tab bar is on each tab's first page only (projects/nav-stacks NV008, amended 2026-12-19): a section or any page
// pushed hides it, on every tab. The list under a pushed page keeps its room for the bar, so it doesn't move while the
// page slides.
TEST(ShellLayoutRmlTest, TheTabBarIsOnEachTabsFirstPageOnly) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  SetChat(state, false);
  state.nav_tab = NavTab::Me;
  const auto root = [&state]() { return ShellLayoutRml(state, false, "").ShellRoot(); };
  const auto push = [&state](const char* key) {
    PaneState pane;
    pane.spec.key = key;
    pane.id = 7;
    PushPage(state, pane);
  };

  for (const NavTab tab : {NavTab::Me, NavTab::Sessions, NavTab::Home}) {
    state.nav_tab = tab;
    EXPECT_TRUE(Has(root(), "id=\"shell-bottom-chrome\"")) << "nothing pushed";
    for (const char* key : {"settings_section", "settings_page", "contact_detail", "new_chat", "people_picker"}) {
      PopAllPages(state);
      push(key);
      EXPECT_EQ(ShellLayout::CompactTabBarDp(state), 0.f) << key;
      EXPECT_FALSE(Has(root(), "id=\"shell-bottom-chrome\"")) << key;
      EXPECT_FALSE(Has(root(), "shell-nav-page--no-tab-bar")) << key << ": the list under keeps its room";
    }
    PopAllPages(state);
    EXPECT_TRUE(Has(root(), "id=\"shell-bottom-chrome\"")) << "back on its first page";
  }
  state.nav_tab = NavTab::Me;

  // A chat kept on Chats' stack is not on screen under Settings: Settings keeps its bar, and the chat view has none.
  state.nav_tab = NavTab::Sessions;
  SetChat(state, true);
  state.nav_tab = NavTab::Me;
  EXPECT_TRUE(Has(root(), "id=\"shell-bottom-chrome\""));
  EXPECT_FALSE(Has(root(), "shell-chat-overlay"));
  state.nav_tab = NavTab::Sessions;
  EXPECT_TRUE(Has(root(), "shell-chat-overlay"));
  EXPECT_FALSE(Has(root(), "id=\"shell-bottom-chrome\""));
  SetChat(state, false);

  state.nav_tab = NavTab::Me;
  state.column_layout = ColumnLayout::Split;
  state.rail = true;
  EXPECT_EQ(ShellLayout::CompactTabBarDp(state), 0.f) << "the desktop has its rail";
  EXPECT_FALSE(Has(root(), "shell-nav-page--no-tab-bar")) << "the wide layout has no compact list";
}

// Phones have no Contacts tab (projects/nav-stacks NV006): Contacts is pushed over what shows, a chat too, which its
// back shows again.
TEST(ShellLayoutRmlTest, ContactsIsAPagePushedOverAnOpenChat) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  state.nav_tab = NavTab::Sessions;
  SetChat(state, true);
  PaneState contacts;
  contacts.spec.key = "contacts";
  contacts.id = 5;
  PushPage(state, contacts);
  const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(rml, "shell-chat-overlay")) << "the chat stays under it";
  EXPECT_TRUE(Has(rml, "id=\"pane-body-contacts\""));
  EXPECT_FALSE(Has(rml, "shell-bottom-chrome"));
}

// DEV/PLAN-minimal-nav.md G: the phone backs are the round button (shell-back-btn stays: the swipe-back's chrome);
// the desktop's pushed page keeps its plain back.
TEST(ShellLayoutRmlTest, ThePhoneBacksAreRoundButtons) {
  // The stack's back is the bar's one round chevron (projects/nav-stacks NV001, NV003); the pages draw none.
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  SetChat(state, true);
  const std::string chat = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(
      Has(chat,
          "<button class=\"shell-stack-back shell-circle-btn\" id=\"shell-stack-back\" type=\"button\" "
          "data-if=\"stack_back_shown\" data-event-click=\"stack_back()\"><span class=\"shell-circle-btn-face\">"));
  EXPECT_EQ(Count(chat, "icons/v2/back.svg"), 1u) << "one back: the bar's";
  EXPECT_FALSE(Has(chat, "</svg>返回")) << "no word";

  SetChat(state, false);
  PaneState pushed;
  pushed.spec.key = "contact_detail";
  pushed.id = 4;
  PushPage(state, pushed);
  const std::string page = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_EQ(Count(page, "icons/v2/back.svg"), 1u) << "one back: the bar's";
  EXPECT_FALSE(Has(page, "transient_back()"));
  // The page's items and those of the one under it, in two slots ShellHost fills (projects/nav-stacks § 3).
  EXPECT_TRUE(Has(page,
                  "<div class=\"shell-stack-block shell-stack-block--under\" id=\"shell-stack-block-under\">"
                  "</div><div class=\"shell-stack-block\" id=\"shell-stack-block\"></div>"));
  // Its title and the one under it cross-fade on a pop (NV004); the pages' own title rows are hidden on the phone.
  EXPECT_TRUE(Has(page,
                  "<p class=\"shell-stack-title\" id=\"shell-stack-title\">{{stack_title}}</p>"
                  "<p class=\"shell-stack-title shell-stack-title--under\" id=\"shell-stack-title-under\">"
                  "{{stack_title_under}}</p>"));
  state.column_layout = ColumnLayout::Split;
  state.rail = true;
  const std::string desktop = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(desktop, "<button class=\"shell-back-btn\" type=\"button\" data-event-click=\"transient_back()\">"));
  EXPECT_FALSE(Has(desktop, "shell-circle-btn"));

  EXPECT_FALSE(Has(desktop, "shell-stack-bar")) << "the desktop has no stack bar";

  // The views' own backs: only the group picker's (a sheet with steps, nv6). Settings' home is a tab's first page and
  // has none; its sections, a page over one, and Contacts are entries of the stack and use the bar's (NV006, NV007).
  const std::string settings = ReadAsset("views/settings.rml");
  EXPECT_FALSE(Has(settings, "settings-back-btn"));
  EXPECT_FALSE(Has(settings, "back_to_list()"));
  EXPECT_FALSE(Has(settings, "close_security_page()"));
  EXPECT_FALSE(Has(settings, "pane-nav-back"));
  EXPECT_FALSE(Has(settings, "hidden_tab_back"));
  EXPECT_TRUE(Has(settings, "{{i18n:settings.title}}"));
  EXPECT_FALSE(Has(ReadAsset("views/contacts.rml"), "pane-nav-back"));
  EXPECT_FALSE(Has(ReadAsset("views/contacts.rml"), "hidden_tab_back"));
  // The people picker's name step goes back from its sheet's own bar, with the sheet's quiet disc (like its X).
  const std::string picker = ReadAsset("views/people_picker.rml");
  EXPECT_FALSE(Has(picker, "people-picker-back-circle"));
  EXPECT_TRUE(Has(picker,
                  "<button class=\"people-picker-bar-back\" type=\"button\" data-if=\"step == 'name'\" "
                  "data-event-click=\"back_picker()\">\n"
                  "        <span class=\"sheet-icon-disc\"><svg src=\"../icons/v2/back.svg\""));
  // The scanner's back over the camera is the same round button (dark glass), with no text.
  const std::string scan = ReadAsset("views/qr_scan.rml");
  EXPECT_TRUE(Has(scan, "class=\"qr-scan-back shell-circle-btn\" type=\"button\" data-event-click=\"cancel_scan()\""));
  EXPECT_TRUE(Has(scan, "<span class=\"shell-circle-btn-face\"><svg src=\"../icons/v2/back.svg\" width=\"24\""));
  // Every phone back that is a button of its own has no "Back" word beside the round one.
  EXPECT_EQ(Count(ReadAsset("views/settings.rml"), "common.back"), 0u);
  EXPECT_EQ(Count(ReadAsset("views/contacts.rml"), "common.back"), 0u);
  const std::string css = ReadAsset("themes/components.rcss");
  const size_t face = css.find(".shell-layer-compact .shell-circle-btn-face {");
  ASSERT_NE(face, std::string::npos);
  EXPECT_EQ(css.find("width: 44dp;\n  height: 44dp;", face), css.find("width:", face)) << "a 44dp disc";
  const size_t button = css.find(".shell-layer-compact .shell-circle-btn {");
  ASSERT_NE(button, std::string::npos);
  EXPECT_NE(css.find("width: 52dp;\n  height: 52dp;", button), std::string::npos) << "in a 52dp target";
}

// Kenneth 2026-11-03: on Home the dock and the tab bar read as two hard lines; there they are one bottom area.
TEST(ShellLayoutRmlTest, ThePhoneTabBarIs66dpWith10dpWordsUnderTheIcons) {
  // An icon over a small word per segment, the chosen word bold; every segment flexes to an equal share.
  const std::string css = ReadAsset("themes/components.rcss");
  const size_t bar = css.find(".shell-nav-rail--capsule {");
  ASSERT_NE(bar, std::string::npos);
  const auto dp = [](const float value) { return "height: " + std::to_string(static_cast<int>(value)) + "dp;"; };
  const float band = ShellConfig{}.compact_nav_height_dp;
  EXPECT_EQ(css.find(dp(band), bar), css.find("height:", bar)) << "the band the page insets count on";
  // The spacer at the end of a scrolling tab page keeps its last row 16dp above the bar.
  const size_t clear = css.find(".shell-layer-compact .tab-bar-clear {");
  ASSERT_NE(clear, std::string::npos);
  EXPECT_EQ(css.find(dp(band + 16.f), clear), css.find("height:", clear));
  const size_t label = css.find(".shell-nav-rail--capsule .shell-nav-tab-label {");
  ASSERT_NE(label, std::string::npos);
  EXPECT_EQ(css.find("font-size: 10dp;", label), css.find("font-size:", label));
  const size_t active = css.find(".shell-nav-rail--capsule .shell-nav-tab--active .shell-nav-tab-label {");
  ASSERT_NE(active, std::string::npos);
  EXPECT_EQ(css.find("font-weight: bold;", active), css.find("font-weight:", active));
}

// The words sit in a floating glass capsule that fits inside the 66dp band, 6dp above and below each icon and word; the
// pill under the chosen word is the capsule's own (one per bar, so it can slide), not a fill on each word. TabPill
// places it by the segments' `tab`: no per-segment rule or binding is left in the markup or the stylesheet.
TEST(ShellLayoutRmlTest, ThePhoneTabBarIsAGlassCapsuleWithASlidingPill) {
  const std::string phone = ReadAsset("views/nav_rail.rml");
  EXPECT_TRUE(Has(phone, "class=\"shell-nav-capsule-material\""));
  EXPECT_TRUE(Has(phone, "id=\"shell-nav-pill\""));
  EXPECT_LT(phone.find("shell-nav-pill-track"), phone.find("shell-nav-tab ")) << "the pill paints under the words";
  for (const char* tab : {"home", "sessions", "me"}) {
    EXPECT_TRUE(Has(phone, std::string("class=\"shell-nav-tab\" type=\"button\" tab=\"") + tab + "\"")) << tab;
  }
  EXPECT_FALSE(Has(phone, "shell-nav-pill--"));
  const std::string css = ReadAsset("themes/components.rcss");
  const size_t capsule = css.find(".shell-nav-rail--capsule .shell-nav-rail-inner {");
  ASSERT_NE(capsule, std::string::npos);
  EXPECT_EQ(css.find("height: 56dp;", capsule), css.find("height:", capsule)) << "inside the 66dp band";
  const size_t segment = css.find(".shell-nav-rail--capsule .shell-nav-tab {");
  ASSERT_NE(segment, std::string::npos);
  EXPECT_EQ(css.find("height: 48dp;", segment), css.find("height:", segment))
      << "22dp icon + 2dp + 12dp word + 2 x 6dp";
  EXPECT_FALSE(Has(css, "shell-nav-pill--")) << "no place per segment";
  const size_t pill = css.find("\n.shell-nav-pill {");
  ASSERT_NE(pill, std::string::npos);
  EXPECT_EQ(css.find("transition", pill), css.find("transition", css.find("}", pill))) << "TabPill moves it, not CSS";
  // The blur is on the material layer: the engine draws none on an element with children.
  EXPECT_TRUE(Has(css, ".shell-bottom-chrome--frost .shell-nav-capsule-material {\n  backdrop-filter: blur(20px);"));
  const std::string colors = ReadAsset("themes/colors-light.rcss");
  EXPECT_TRUE(Has(colors, ".shell-nav-pill {"));
  EXPECT_FALSE(Has(colors, ".shell-nav-tab--active .shell-nav-tab-text-wrap {")) << "no second pill on the word";
}

// A chat opened from Chats is pushed over the list, iOS style: the list stays under it, 30% to the left and dimmed,
// and moves with the chat (Slide::Push).
TEST(ShellLayoutRmlTest, TheChatsListStaysUnderAPushedChatWithItsDim) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  SetChat(state, true);
  const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  const size_t under = rml.find("shell-nav-page--under");
  ASSERT_NE(under, std::string::npos);
  const size_t dim = rml.find("<div class=\"shell-under-dim\"></div>", under);
  ASSERT_NE(dim, std::string::npos);
  EXPECT_LT(dim, rml.find("id=\"shell-chat-overlay\"")) << "inside the list, not over the chat";

  const std::string css = ReadAsset("themes/components.rcss");
  const size_t resting = css.find(".shell-nav-page--under {\n  position: relative;");
  ASSERT_NE(resting, std::string::npos);
  char shift[48];
  std::snprintf(shift, sizeof(shift), "transform: translateX(-%.0f%%);", Slide::kUnderShiftPercent);
  EXPECT_EQ(css.find(shift, resting), css.find("transform:", resting)) << "the code's shift is the stylesheet's";
  // No page slides by percent: a page just built has no width when its move starts (Slide). The one percent slide is
  // a sheet's steps, laid out long before their class changes (SlideLayoutTest.ASheetsStepsSlideLikeAPushAndBack).
  const std::string steps = ".shell-page-sheet .people-picker--steps .people-picker-name {\n  transform: ";
  const size_t percent = css.find("translateX(100%)");
  ASSERT_NE(percent, std::string::npos);
  EXPECT_EQ(css.find(steps + "translateX(100%)"), percent - steps.size()) << "the picker's steps only";
  EXPECT_EQ(css.find("translateX(100%)", percent + 1), std::string::npos) << "no percent slides for pages (Slide)";
  EXPECT_NE(ReadAsset("themes/colors-light.rcss").find(".shell-under-dim {"), std::string::npos);

  state.nav_stacks = {};
  state.nav_tab = NavTab::Home; // a chat over AI: nothing under it to move
  SetChat(state, true);
  EXPECT_EQ(ShellLayoutRml(state, false, "").ShellRoot().find("shell-under-dim"), std::string::npos);
}

namespace {
PaneState Pushed(const char* key, const int id) {
  PaneState page;
  page.spec.key = key;
  page.spec.role = PaneRole::Transient;
  page.id = id;
  return page;
}
} // namespace

// A pushed page is the same page in both layouts: its pane is a `shell-page` on the phone (in the window, under the
// stack bar) and in a split (in the detail column, pushed with its back or a list's pick), so its look and touch
// scrolling key on the page, not on the phone's layer (projects/adaptive-layout CURRENT_STATE § One page mechanism).
TEST(ShellLayoutRmlTest, APushedPageHasOneFrameInBothLayouts) {
  for (const ColumnLayout layout : {ColumnLayout::Stacked, ColumnLayout::Split}) {
    for (const bool picked : {false, true}) {
      SCOPED_TRACE(std::string(layout == ColumnLayout::Split ? "split" : "stacked") + (picked ? ", picked" : ""));
      ShellState state = WithChatPane(layout);
      PaneState page = Pushed("group_info", 1);
      page.picked = picked;
      PushPage(state, page);
      const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
      const size_t pane = rml.find("id=\"pane-group_info\"");
      ASSERT_NE(pane, std::string::npos);
      const size_t open = rml.rfind("<div class=\"", pane);
      const std::string classes = rml.substr(open, pane - open);
      EXPECT_TRUE(Has(classes, " shell-page\"") || Has(classes, " shell-page ")) << classes;
      EXPECT_EQ(Count(rml, "shell-page\""), 1u) << "one page frame";
    }
  }
}

// A page pushed over a chat (a person, the group's info) covers it as the chat covers the Chats list: the chat stays
// drawn under it, drifted and dimmed, so the push and a swipe back show it beside the page.
TEST(ShellLayoutRmlTest, AChatStaysUnderAPagePushedOverItWithItsDim) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  SetChat(state, true);
  PushPage(state, Pushed("group_info", 1));
  const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  const size_t chat = rml.find("shell-chat-overlay--under");
  ASSERT_NE(chat, std::string::npos);
  const size_t dim = rml.find("<div class=\"shell-under-dim\"></div>", chat);
  ASSERT_NE(dim, std::string::npos);
  EXPECT_LT(dim, rml.find("id=\"shell-transient-layer\"")) << "inside the chat, not over the page";
  EXPECT_EQ(rml.find("id=\"shell-transient-under\""), std::string::npos) << "one page: nothing pushed under it";

  const std::string css = ReadAsset("themes/components.rcss");
  char shift[48];
  std::snprintf(shift, sizeof(shift), "transform: translateX(-%.0f%%);", Slide::kUnderShiftPercent);
  for (const char* rule :
       {".shell-chat-overlay.shell-chat-overlay--under {", ".shell-layer-transient.shell-layer-transient--under {"}) {
    const size_t at = css.find(rule);
    ASSERT_NE(at, std::string::npos) << rule;
    EXPECT_EQ(css.find(shift, at), css.find("transform:", at)) << rule << ": the code's shift is the stylesheet's";
    EXPECT_LT(css.find("pointer-events: none;", at), css.find("}", at)) << rule << ": out of reach while covered";
  }

  SetChat(state, false); // a page over a tab's page: no chat under it
  EXPECT_EQ(ShellLayoutRml(state, false, "").ShellRoot().find("shell-chat-overlay--under"), std::string::npos);
}

// The first page pushed over a tab's own page (New chat over Chats, a person over Contacts, the blocked list over Me)
// covers it as a chat covers the Chats list: the tab's page is marked to sit drifted and dimmed under it, with its dim
// inside; the tab bar stays over both. A chat under the page is the one covered instead, and a second page covers the
// first page, not the tab's.
TEST(ShellLayoutRmlTest, TheTabsPageStaysUnderTheFirstPagePushedOverItWithItsDim) {
  for (const NavTab tab : {NavTab::Home, NavTab::Sessions, NavTab::Contacts, NavTab::Me}) {
    SCOPED_TRACE(static_cast<int>(tab));
    ShellState state = WithChatPane(ColumnLayout::Stacked);
    state.nav_tab = tab;
    EXPECT_FALSE(ShellLayout::NavPageUnderTransient(state)) << "nothing pushed";
    PushPage(state, Pushed("contact_detail", 1));
    ASSERT_TRUE(ShellLayout::NavPageUnderTransient(state));
    const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
    const size_t page = rml.find("id=\"shell-nav-page\"");
    ASSERT_NE(page, std::string::npos);
    const size_t open = rml.rfind("<div class=\"shell-nav-page", page);
    EXPECT_NE(rml.substr(open, page - open).find(" shell-nav-page--under"), std::string::npos);
    const size_t dim = rml.find("<div class=\"shell-under-dim\"></div>", page);
    ASSERT_NE(dim, std::string::npos);
    EXPECT_LT(dim, rml.find("id=\"shell-transient-layer\"")) << "inside the tab's page, not over the pushed one";

    PushPage(state, Pushed("blocked_people", 2));
    EXPECT_FALSE(ShellLayout::NavPageUnderTransient(state)) << "the first page is the one under the second";
  }

  ShellState state = WithChatPane(ColumnLayout::Stacked);
  state.nav_tab = NavTab::Sessions;
  SetChat(state, true);
  PushPage(state, Pushed("group_info", 1));
  EXPECT_FALSE(ShellLayout::NavPageUnderTransient(state)) << "the chat is under the page";
  EXPECT_TRUE(ShellLayout::ChatUnderTransient(state));
  PopAllPages(state);
  state.nav_tab = NavTab::Me; // Chats keeps the chat on its stack; Settings shows, a page over it
  PushPage(state, Pushed("contact_detail", 2));
  EXPECT_TRUE(ShellLayout::NavPageUnderTransient(state));
  EXPECT_FALSE(ShellLayout::ChatUnderTransient(state));
  state.column_layout = ColumnLayout::Split;
  state.rail = true;
  EXPECT_FALSE(ShellLayout::NavPageUnderTransient(state)) << "phones only";
}

// A page pushed over another page (a member's page over the group's info): the one under is drawn with its content,
// drifted and dimmed, before the top one; the chat further down is not drifted.
TEST(ShellLayoutRmlTest, ThePageUnderAPushedPageIsDrawnUnderItWithItsDim) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  SetChat(state, true);
  PushPage(state, Pushed("group_info", 1));
  PushPage(state, Pushed("contact_detail", 2));
  const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  const size_t under = rml.find("id=\"shell-transient-under\"");
  const size_t top = rml.find("id=\"shell-transient-layer\"");
  ASSERT_NE(under, std::string::npos);
  ASSERT_NE(top, std::string::npos);
  EXPECT_LT(under, top);
  EXPECT_NE(rml.rfind("shell-layer-transient--under", under), std::string::npos);
  const size_t content = rml.find("id=\"pane-body-group_info\"", under);
  EXPECT_LT(content, top) << "the group's info is drawn in the page under";
  EXPECT_LT(rml.find("shell-under-dim", under), top);
  EXPECT_NE(rml.find("id=\"pane-body-contact_detail\"", top), std::string::npos);
  EXPECT_EQ(rml.find("shell-chat-overlay--under"), std::string::npos) << "two pages: the chat is not the one under";
  EXPECT_EQ(ShellLayout::TransientUnder(state), &ShellLayout::Stack(state).Entries()[1].page) << "under the chat";
  EXPECT_FALSE(ShellLayout::TransientUnderBlank(state));
}

// One view has one model, which shows the top page: Add members over the member list (both the people picker) draws
// the page under blank, so it never shows the top page's rows or ids twice.
TEST(ShellLayoutRmlTest, APageUnderOneWithTheSameViewIsDrawnBlank) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  PushPage(state, Pushed("people_picker", 1));
  PushPage(state, Pushed("people_picker", 2));
  const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  const size_t under = rml.find("id=\"shell-transient-under\"");
  const size_t top = rml.find("id=\"shell-transient-layer\"");
  ASSERT_NE(under, std::string::npos);
  ASSERT_NE(top, std::string::npos);
  EXPECT_EQ(rml.find("id=\"pane-body-people_picker\""), rml.rfind("id=\"pane-body-people_picker\""))
      << "one pane for the view";
  EXPECT_GT(rml.find("id=\"pane-body-people_picker\""), top) << "in the top page";
  EXPECT_LT(rml.find("shell-under-dim", under), top) << "the blank page still dims as it is covered";
  EXPECT_TRUE(ShellLayout::TransientUnderBlank(state));

  state.column_layout = ColumnLayout::Split; // the wide layout draws only the top page
  EXPECT_EQ(ShellLayout::TransientUnder(state), nullptr);
}

// The stylesheet rests what Slide moves (Motion: one place for every slide's time): a sheet's stops move as long as it
// rises, and no CSS slide is left that would not move or would fight Slide.
TEST(ShellLayoutRmlTest, TheStylesheetRestsWhatSlideMovesAndRunsNoSlideOfItsOwn) {
  const std::string css = ReadAsset("themes/components.rcss");
  const size_t sheet = css.find("\n.shell-page-sheet {\n");
  ASSERT_NE(sheet, std::string::npos);
  char stops[48];
  std::snprintf(stops, sizeof(stops), "transition: top %.1fs cubic-out;", Motion::kSheet.seconds);
  EXPECT_EQ(css.find(stops, sheet), css.find("transition:", sheet)) << "a stop moves as long as the sheet rises";
  for (const char* gone : {"shell-drawer-in", "shell-drawer-layer--enter", "shell-page-sheet-in",
                           "shell-page-sheet-enter", "shell-page-enter", "translateY(100%)", "translateX(-100%)"}) {
    EXPECT_EQ(css.find(gone), std::string::npos) << gone;
  }
}

TEST(ShellLayoutRmlTest, OnlyHomeMarksTheTabBarToBlendWithTheDock) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  SetChat(state, false);
  state.nav_tab = NavTab::Home;
  EXPECT_TRUE(Has(ShellLayoutRml(state, false, "").ShellRoot(), "shell-bottom-chrome--home"));
  for (const NavTab tab : {NavTab::Sessions, NavTab::Contacts, NavTab::Me}) {
    state.nav_tab = tab;
    EXPECT_FALSE(Has(ShellLayoutRml(state, false, "").ShellRoot(), "shell-bottom-chrome--home"));
  }
  // The band under Home's capsule, down over the home indicator, is the dock's own colour (Hongwei 2026-12-17: a grey
  // band showed under the capsule), frosted or not; no seam between them.
  const std::string tmpl = ReadAsset("themes/colors.rcss.tmpl");
  const auto token_of = [&](const char* rule) {
    const size_t at = tmpl.find(rule);
    EXPECT_NE(at, std::string::npos) << rule;
    const size_t open = tmpl.find("background-color: {{", at);
    return tmpl.substr(open, tmpl.find("}}", open) + 2 - open);
  };
  const std::string dock = token_of("\n.shell-layer-compact .home-landing {");
  EXPECT_EQ(dock, "background-color: {{x-dock}}");
  EXPECT_EQ(token_of("\n.shell-bottom-chrome--home,\n.shell-bottom-chrome--home.shell-bottom-chrome--frost {"), dock);
  EXPECT_EQ(tmpl.find("home-dock-seam"), std::string::npos);
  EXPECT_EQ(ReadAsset("views/home.rml").find("home-dock-seam"), std::string::npos);
}

// The send-preview tray (rail.rcss): its layer is a scrim with the page's own class (so the whole-window scrim can be
// left clear), and a frame ShellHost can find by id to put over the conversation column; frosted only while
// Transparency is on.
TEST(ShellLayoutRmlTest, TheWideSendPreviewLayerHasItsOwnScrimClassAFrameIdAndFrostOnlyWithTransparency) {
  ShellState state = WithChatPane(ColumnLayout::Split);
  OverlayEntry layer;
  layer.id = 9;
  layer.key = "picture_send";
  layer.full_screen = true;
  state.overlay_stack.push_back(layer);
  state.compact_chrome_frost = true;
  state.reduce_transparency = false;
  std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(rml, "class=\"shell-scrim shell-scrim--picture_send\""));
  EXPECT_TRUE(Has(rml, "class=\"shell-frame shell-frame--picture_send shell-frame--frost\" id=\"shell-frame-9\""));
  state.reduce_transparency = true;
  rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(rml, "class=\"shell-frame shell-frame--picture_send\" id=\"shell-frame-9\"")) << "solid";
  EXPECT_FALSE(Has(rml, "shell-frame--frost"));
}

// Every phone sheet (Kenneth 2026-11-04): its stop is its class (4/5 = --large, --half and --small also lighten the
// scrim, full has none), and its X is a 44dp button around a small grey disc.
TEST(ShellLayoutRmlTest, ASheetCarriesTheClassOfItsStop) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  OverlayEntry sheet;
  sheet.id = 7;
  sheet.key = "new_chat";
  sheet.page_sheet = true;
  state.overlay_stack.push_back(sheet);
  std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(rml, "shell-page-sheet--large")) << "every sheet opens at 4/5";
  EXPECT_FALSE(Has(rml, "--half"));
  EXPECT_TRUE(Has(rml, "<span class=\"sheet-icon-disc\"><svg src=\"../icons/v2/close.svg\" width=\"12\""));
  state.overlay_stack.back().sheet_detent = SheetDetent::Half;
  rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(rml, "shell-page-sheet--half"));
  EXPECT_TRUE(Has(rml, "shell-layer-sheet--half"));
  EXPECT_FALSE(Has(rml, "shell-page-sheet--large"));
  state.overlay_stack.back().sheet_detent = SheetDetent::Small;
  rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(rml, "shell-page-sheet--small"));
  EXPECT_TRUE(Has(rml, "shell-layer-sheet--small")) << "the scrim lightest at a third";
  EXPECT_FALSE(Has(rml, "--half"));
  state.overlay_stack.back().sheet_detent = SheetDetent::Full;
  rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_FALSE(Has(rml, "--half"));
  EXPECT_FALSE(Has(rml, "--small"));
  EXPECT_FALSE(Has(rml, "--large"));
}

// A sheet with steps draws its own bar, with its Cancel at the left (PaneSpec::own_bar, projects/nav-stacks § 4): the
// shell leaves out its X; the grab handle stays.
TEST(ShellLayoutRmlTest, ASheetWithItsOwnBarHasNoX) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  OverlayEntry sheet;
  sheet.id = 7;
  sheet.key = "people_picker";
  sheet.page_sheet = true;
  state.overlay_stack.push_back(sheet);
  EXPECT_TRUE(Has(ShellLayoutRml(state, false, "").ShellRoot(), "shell-page-sheet-close"));
  state.overlay_stack.back().own_bar = true;
  const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_FALSE(Has(rml, "shell-page-sheet-close"));
  EXPECT_FALSE(Has(rml, "close.svg"));
  EXPECT_TRUE(Has(rml, "<div class=\"shell-page-sheet-grabber\"></div>"));
  EXPECT_TRUE(Has(rml, "id=\"overlay-body-7\""));
}

// The phone scanner (Kenneth 2026-11-04, WeChat style): a full-screen layer with no scrim, frame or X of the shell's;
// the view brings its own back. Desktop keeps the centred panel with its close button.
TEST(ShellLayoutRmlTest, AFullScreenLayerHasNoScrimFrameOrCloseButtonOnPhones) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  OverlayEntry scan;
  scan.id = 9;
  scan.key = "qr_scan";
  scan.full_screen = true;
  state.overlay_stack.push_back(scan);
  std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(rml, "class=\"shell-layer shell-layer-overlay shell-layer-full-screen\" id=\"shell-full-screen-9\""));
  EXPECT_TRUE(Has(rml, "<div class=\"shell-overlay-body shell-layer-compact\" id=\"overlay-body-9\">"));
  EXPECT_FALSE(Has(rml, "close_layer(9)")) << "no scrim tap or X closes it: the view's back does";
  EXPECT_FALSE(Has(rml, "shell-frame"));
  state.column_layout = ColumnLayout::Split;
  state.rail = true;
  rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_FALSE(Has(rml, "shell-layer-full-screen"));
  EXPECT_TRUE(Has(rml, "shell-frame"));
  EXPECT_TRUE(Has(rml, "close_layer(9)"));
}

// A desktop computer's scanner is edge to edge too, in any window width and with its own class (the phone's rules do
// not apply); an iPad's expanded layout keeps the framed panel, and another full-screen page (a link code) keeps its
// frame on a computer.
TEST(ShellLayoutRmlTest, TheScannerFillsTheWindowOnADesktopComputerOnly) {
  ShellState state = WithChatPane(ColumnLayout::Split);
  OverlayEntry scan;
  scan.id = 9;
  scan.key = "qr_scan";
  scan.full_screen = true;
  state.overlay_stack.push_back(scan);
  state.desktop_computer = true;
  for (const ColumnLayout mode : {ColumnLayout::Split, ColumnLayout::Stacked}) {
    state.column_layout = mode;
    state.rail = state.column_layout == ColumnLayout::Split;
    const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
    EXPECT_TRUE(Has(rml, "shell-layer-full-screen\" id=\"shell-full-screen-9\""));
    EXPECT_TRUE(Has(rml, "<div class=\"shell-overlay-body shell-layer-computer\" id=\"overlay-body-9\">"));
    EXPECT_FALSE(Has(rml, "close_layer(9)"));
  }
  state.overlay_stack.back().key = "qr_full";
  state.column_layout = ColumnLayout::Split;
  state.rail = true;
  EXPECT_FALSE(Has(ShellLayoutRml(state, false, "").ShellRoot(), "shell-layer-full-screen"));
  state.overlay_stack.back().key = "qr_scan";
  state.desktop_computer = false; // an iPad
  const std::string ipad = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_FALSE(Has(ipad, "shell-layer-full-screen"));
  EXPECT_TRUE(Has(ipad, "close_layer(9)"));
}

// The picture viewer (projects/in-app-reader ir3) fills a desktop computer's window like the scanner, with the same
// class; an iPad's expanded layout keeps the framed panel.
TEST(ShellLayoutRmlTest, ThePictureViewerFillsTheWindowOnADesktopComputer) {
  ShellState state = WithChatPane(ColumnLayout::Split);
  state.rail = true;
  OverlayEntry viewer;
  viewer.id = 11;
  viewer.key = "picture_viewer";
  viewer.full_screen = true;
  state.overlay_stack.push_back(viewer);
  state.desktop_computer = true;
  const std::string computer = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(computer, "shell-layer-full-screen\" id=\"shell-full-screen-11\""));
  EXPECT_TRUE(Has(computer, "<div class=\"shell-overlay-body shell-layer-computer\" id=\"overlay-body-11\">"));
  EXPECT_FALSE(Has(computer, "close_layer(11)"));
  state.desktop_computer = false; // an iPad
  const std::string ipad = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_FALSE(Has(ipad, "shell-layer-full-screen"));
  EXPECT_TRUE(Has(ipad, "close_layer(11)"));
}

// The phone chat draws no bar of its own: the stack bar over it has the back, the chat's header (chat_bar.rml, mounted
// into its slot) and the bar's material (projects/nav-stacks NV001, nv5).
TEST(ShellLayoutRmlTest, ACompactChatHasNoBarOfItsOwnAndTheStackBarHoldsTheBackAndTheMaterial) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  SetChat(state, true);
  const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_FALSE(Has(rml, "shell-chat-overlay-chrome"));
  const size_t body = rml.find("id=\"pane-body-chat\"");
  const size_t bar = rml.find("id=\"shell-stack-bar\"");
  const size_t back = rml.find("stack_back()");
  ASSERT_NE(body, std::string::npos);
  ASSERT_NE(bar, std::string::npos);
  EXPECT_LT(body, bar) << "the stack bar is drawn after (over) the chat page";
  EXPECT_GT(back, bar) << "the back is the stack bar's";
  EXPECT_GT(rml.find("class=\"bar-material"), bar) << "and so is the material";
  EXPECT_TRUE(Has(rml, "icons/v2/back.svg"));
  EXPECT_FALSE(Has(rml, "chat-header")) << "the header is mounted into the bar's slot, not drawn by the shell";
}

// The hold-to-talk bubble is a child of the chat overlay with a childless material layer (the engine draws no backdrop
// blur on an element that has children). The chat view's frame stays at two blurred regions: the stack bar's, and the
// bubble's (the composer bar is clear), so the composer's own frost needs no switching off. Transparency off: no blur
// class.
TEST(ShellLayoutRmlTest, TheVoiceBubbleIsInTheChatOverlayAndKeepsTheFrameAtTwoBlurs) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  SetChat(state, true);
  const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  const size_t overlay = rml.find("class=\"shell-chat-overlay");
  ASSERT_NE(overlay, std::string::npos);
  EXPECT_TRUE(Has(rml.substr(overlay, 80), "shell-chat-overlay--frost")) << "Transparency on: the blur is the bubble's";
  const size_t bubble = rml.find("class=\"voice-bubble\"");
  const size_t bar = rml.find("shell-composer-bar");
  ASSERT_NE(bubble, std::string::npos);
  EXPECT_GT(bubble, bar) << "above the composer bar";
  EXPECT_EQ(Count(rml, "class=\"voice-bubble-material\"></div>"), 1U) << "one material layer, no children";
  EXPECT_NE(rml.find("data-style-left=\"voice_bubble_left\"", bubble), std::string::npos);
  // Blurred regions in a frame: the stack bar's material + the bubble's (only while it is shown), never the composer's.
  EXPECT_EQ(Count(rml, "bar-material--frost"), 1U);
  EXPECT_EQ(Count(rml, "surface-chrome--frost"), 0U) << "the composer mount has none";
  state.reduce_transparency = true;
  const std::string opaque = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_FALSE(Has(opaque, "shell-chat-overlay--frost")) << "Transparency off: an opaque bubble, no blur class";
  EXPECT_FALSE(Has(opaque, "shell-chat-overlay--glass"));
  EXPECT_TRUE(Has(opaque, "voice-bubble-material")) << "still there, opaque";
}

// #188 / #202: over a chat only the stack bar is frosted; the composer bar is clear (a floating pill and two round
// buttons, no material child). A page pushed over the chat keeps the one frosted bar, the stack bar; Transparency off
// leaves none.
TEST(ShellLayoutRmlTest, OverAChatOnlyTheStackBarIsFrostedAndTheComposerBarIsClear) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  SetChat(state, true);
  const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_EQ(Count(rml, "bar-material--frost"), 1U) << "the stack bar only";
  EXPECT_EQ(Count(rml, "class=\"bar-material"), 1U) << "the composer bar has no material child";
  const size_t stack_bar = rml.find("id=\"shell-stack-bar\"");
  const size_t bar = rml.find("shell-composer-bar");
  const size_t mount = rml.find("id=\"shell-composer-mount\"");
  ASSERT_NE(stack_bar, std::string::npos);
  ASSERT_NE(bar, std::string::npos);
  EXPECT_GT(rml.find("bar-material--frost"), stack_bar);
  EXPECT_LT(rml.find("bar-material--frost", stack_bar), rml.find("back.svg", stack_bar))
      << "the material is the bar's first child";
  ASSERT_NE(mount, std::string::npos);
  ASSERT_LT(bar, stack_bar) << "the stack bar is drawn over the chat";
  EXPECT_GT(rml.find("bar-material", bar), stack_bar) << "nothing under the composer mount";
  EXPECT_FALSE(Has(rml, "shell-composer-mount surface-chrome surface-chrome--frost"));
  EXPECT_TRUE(Has(rml, "class=\"shell-stack-bar shell-stack-bar--frost\""));

  ShellState solid = state;
  solid.reduce_transparency = true;
  const std::string opaque = ShellLayoutRml(solid, false, "").ShellRoot();
  EXPECT_EQ(Count(opaque, "bar-material--frost"), 0U);
  EXPECT_EQ(Count(opaque, "class=\"bar-material"), 1U) << "the stack bar's material, solid";
  EXPECT_FALSE(Has(opaque, "shell-stack-bar--frost"));

  ShellState pushed_over = state;
  PaneState pushed;
  pushed.spec.key = "contact_detail";
  pushed.id = 4;
  PushPage(pushed_over, pushed);
  const std::string over = ShellLayoutRml(pushed_over, false, "").ShellRoot();
  EXPECT_EQ(Count(over, "bar-material--frost"), 1U) << "the stack bar, over the page";
  EXPECT_GT(over.find("bar-material--frost"), over.find("id=\"shell-stack-bar\""));
}

// #176 / #177 and projects/nav-stacks nv5: on phones a pushed page draws no bar of its own, whatever it is: its bar is
// the stack bar (back, title, items, material), and its list runs up under it. A desktop window's pushed page keeps its
// own bar with its back.
TEST(ShellLayoutRmlTest, PushedPagesDrawNoBarOfTheirOwnOnPhones) {
  for (const char* key : {"new_chat", "add_contact", "contact_detail", "group_link"}) {
    ShellState state = WithChatPane(ColumnLayout::Stacked);
    PaneState pushed;
    pushed.spec.key = key;
    pushed.id = 4;
    PushPage(state, pushed);
    const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
    EXPECT_TRUE(Has(rml, "class=\"shell-layer shell-layer-transient shell-layer-compact\"")) << key;
    EXPECT_FALSE(Has(rml, "shell-transient-chrome")) << key;
    EXPECT_FALSE(Has(rml, "transient_back()")) << key << ": the back is the stack bar's";
    EXPECT_TRUE(Has(rml, "class=\"shell-stack-bar shell-stack-bar--frost\"")) << key;

    state.column_layout = ColumnLayout::Split;
    state.rail = true;
    const std::string wide = ShellLayoutRml(state, false, "").ShellRoot();
    EXPECT_TRUE(Has(wide, "shell-transient-chrome")) << key;
    EXPECT_TRUE(Has(wide, "transient_back()")) << key;
  }
}

// A tab's first page: the stack bar's title and material follow its large title (ShellLargeTitleScroll); the page itself
// carries no state for them.
TEST(ShellLayoutRmlTest, TheStackBarFollowsTheLargeTitleState) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  SetChat(state, false);
  state.nav_tab = NavTab::Me;
  const std::string rml = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(rml, "data-class-shell-stack-bar--collapsed=\"large_title_collapsed\""));
  EXPECT_TRUE(Has(rml, "data-class-shell-stack-bar--first=\"stack_first_page\""));
  EXPECT_TRUE(Has(rml, "id=\"shell-nav-page\">"));
  EXPECT_FALSE(Has(rml, "large-title-collapsed"));
}

TEST(ShellLayoutRmlTest, AnActiveDialogIsRenderedByItsMountOnlyNotInlineInTheRoot) {
  // A full layout sync while a dialog is open rebuilds the root and then fills the dialog mount;
  // an inline copy in the root would survive dialog_close as a dead OK button over the whole app.
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  state.dialog.active = true;
  state.dialog.kind = OverlayKind::Confirm;
  state.dialog.show_cancel = true;
  const ShellLayoutRml rml(state, false, "");
  EXPECT_TRUE(Has(rml.Dialog(), "shell-layer-dialog"));
  EXPECT_FALSE(Has(rml.ShellRoot(), "shell-layer-dialog"));
  EXPECT_TRUE(Has(rml.ShellRoot(), "id=\"shell-dialog-mount\""));
}

TEST(ShellLayoutRmlTest, ADestructiveConfirmCarriesTheDangerClassAndASplitButtonPair) {
  // The buttons' default labels are words ("OK", "Cancel"); with no strings loaded they would be the long keys and
  // stack, so the result would depend on which test loaded the strings first.
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  state.dialog.active = true;
  state.dialog.kind = OverlayKind::Confirm;
  state.dialog.show_cancel = true;
  const std::string plain = ShellLayoutRml(state, false, "").Dialog();
  EXPECT_FALSE(Has(plain, "shell-dialog--destructive"));
  EXPECT_TRUE(Has(plain, "shell-dialog-ok shell-dialog-ok--split"));
  EXPECT_FALSE(Has(plain, "shell-dialog-actions--stack"));

  state.dialog.destructive = true;
  EXPECT_TRUE(Has(ShellLayoutRml(state, false, "").Dialog(), "shell-dialog--destructive"));

  // An alert has the one button, with no vertical hairline beside it.
  state.dialog.show_cancel = false;
  EXPECT_FALSE(Has(ShellLayoutRml(state, false, "").Dialog(), "shell-dialog-ok--split"));
}

TEST(ShellLayoutRmlTest, ALongButtonLabelStacksTheDialogButtons) {
  EXPECT_FALSE(ShellLayoutRml::DialogButtonsStacked("Cancel", "Delete"));
  EXPECT_FALSE(ShellLayoutRml::DialogButtonsStacked("取消", "移除联系人"));
  EXPECT_TRUE(ShellLayoutRml::DialogButtonsStacked("Cancel", "Remove this device"));
  EXPECT_TRUE(ShellLayoutRml::DialogButtonsStacked("取消", "移除这台设备并退出登录"));

  ShellState state = WithChatPane(ColumnLayout::Stacked);
  state.dialog.active = true;
  state.dialog.show_cancel = true;
  state.dialog.ok_label = "Remove this device";
  EXPECT_TRUE(Has(ShellLayoutRml(state, false, "").Dialog(), "shell-dialog-actions--stack"));
}

// An alert with a second button (a settings "?" answer with "Ask PP Support"): the two sit side by side when both fit
// and stack, OK on top, when one does not; no Cancel either way, and the scrim tap is OK.
TEST(ShellLayoutRmlTest, AnAlertsSecondButtonSitsBesideOkOrStacksUnderIt) {
  ShellState state = WithChatPane(ColumnLayout::Stacked);
  ShellFeedback::ShowAlert(state, "Title", "Message", {}, "OK", "More", [] {});
  const std::string side = ShellLayoutRml(state, false, "").Dialog();
  EXPECT_TRUE(Has(side, "data-event-click=\"dialog_alt()\">More</button>"));
  EXPECT_TRUE(Has(side, "shell-dialog-ok shell-dialog-ok--split"));
  EXPECT_FALSE(Has(side, "shell-dialog-actions--stack"));
  EXPECT_TRUE(Has(side, "class=\"shell-scrim\" data-event-click=\"dialog_ok()\""));
  EXPECT_LT(side.find("dialog_alt()"), side.find("shell-dialog-ok")) << "OK is the right-hand (or top) button";

  ShellFeedback::ShowAlert(state, "Title", "Message", {}, "OK", "Ask PP Support", [] {});
  EXPECT_TRUE(Has(ShellLayoutRml(state, false, "").Dialog(), "shell-dialog-actions--stack"));
  ShellFeedback::DialogOk(state);
}

// The unlock card is frosted glass with Transparency on (material child first) and the plain solid card with it off.
TEST(ShellLayoutRmlTest, ThePinGateCardIsFrostedOnlyWithTransparencyOn) {
  ShellState state;
  state.pin_gate.active = true;
  state.pin_gate.unlock_mode = true;
  state.compact_chrome_frost = true;
  const std::string frosted = ShellLayoutRml(state, false, "").PinGate();
  EXPECT_TRUE(Has(frosted, "shell-pin-gate shell-pin-gate--frost"));
  EXPECT_EQ(Count(frosted, "bar-material--frost"), 1U);
  EXPECT_LT(frosted.find("bar-material--frost"), frosted.find("shell-dialog-title")) << "the material is first";

  state.reduce_transparency = true;
  const std::string solid = ShellLayoutRml(state, false, "").PinGate();
  EXPECT_FALSE(Has(solid, "shell-pin-gate--frost"));
  EXPECT_FALSE(Has(solid, "bar-material"));
}

// Over the "Incoming call, connecting…" page the unlock layer is marked so its scrim goes clear and the card steps aside.
TEST(ShellLayoutRmlTest, ThePinGateOverTheAwaitingCallPageCarriesTheOverCallClass) {
  ShellState state;
  state.pin_gate.active = true;
  state.pin_gate.unlock_mode = true;
  state.compact_chrome_frost = true;
  EXPECT_FALSE(Has(ShellLayoutRml(state, false, "").PinGate(), "shell-pin-gate--over-call"));
  state.call_ring.active = true;
  state.call_ring.awaiting_invite = true;
  const std::string over = ShellLayoutRml(state, false, "").PinGate();
  EXPECT_TRUE(Has(over, "shell-layer shell-layer-dialog shell-pin-gate--over-call\""));
  EXPECT_LT(over.find("shell-pin-gate--over-call"), over.find("shell-scrim")) << "on the layer, above the scrim";
  EXPECT_TRUE(Has(over, "shell-pin-gate shell-pin-gate--frost")) << "the frosted card is unchanged";
  state.call_ring.awaiting_invite = false;
  EXPECT_FALSE(Has(ShellLayoutRml(state, false, "").PinGate(), "shell-pin-gate--over-call"))
      << "a real ring: as before";
}

// DEV/PLAN-pin-gate-redesign.md B: the number pad has no input element (no system keyboard, the PIN bound nowhere);
// the field mode keeps its field, which takes the focus as the gate comes up (Kenneth 2026-11-07).
TEST(ShellLayoutRmlTest, ThePinPadHasNoFieldAndTheFieldModeFocusesItsField) {
  ShellState state;
  state.pin_gate.active = true;
  state.pin_gate.unlock_mode = true;
  state.pin_gate.keypad = true;
  const std::string pad = ShellLayoutRml(state, false, "").PinGate();
  EXPECT_FALSE(Has(pad, "<input"));
  EXPECT_FALSE(Has(pad, "pin_gate_pin"));
  EXPECT_FALSE(Has(pad, "pin_gate_submit()")) << "a full PIN submits itself";
  for (int digit = 0; digit <= 9; ++digit) {
    EXPECT_TRUE(Has(pad, "pin_gate_key(" + std::to_string(digit) + ")")) << digit;
  }
  EXPECT_TRUE(Has(pad, "pin_gate_backspace()"));
  EXPECT_TRUE(Has(pad, "pin_gate_ok()"));
  EXPECT_TRUE(Has(pad, "pin_gate_use_text()")) << "the field is always one tap away";
  EXPECT_FALSE(ShellLayoutRml::PinGateFocusesField(state.pin_gate));

  state.pin_gate.keypad = false;
  const std::string field = ShellLayoutRml(state, false, "").PinGate();
  EXPECT_TRUE(Has(field, std::string("id=\"") + ShellLayoutRml::kPinGateFieldId + "\""));
  EXPECT_TRUE(Has(field, "data-value=\"pin_gate_pin\""));
  EXPECT_FALSE(Has(field, "pin_gate_key("));
  EXPECT_TRUE(Has(field, "pin_gate_use_keypad()"));
  EXPECT_TRUE(ShellLayoutRml::PinGateFocusesField(state.pin_gate));

  for (bool PinGateState::* mode :
       {&PinGateState::chooser_mode, &PinGateState::identity_fork_mode, &PinGateState::link_paste_mode,
        &PinGateState::waiting_device_unlock, &PinGateState::biometric_first}) {
    PinGateState gate = state.pin_gate;
    gate.*mode = true;
    EXPECT_FALSE(ShellLayoutRml::PinGateFocusesField(gate)) << "no PIN field to type in there";
  }
  PinGateState closed;
  EXPECT_FALSE(ShellLayoutRml::PinGateFocusesField(closed));
}

// Face / fingerprint unlock (DEV/PLAN-pin-gate-redesign.md C): the pad's bottom-left key (where no "OK" is due) with
// the face or the fingerprint icon; the field's link by the sensor's name; the hint line when there is one.
TEST(ShellLayoutRmlTest, TheBiometricKeyLinkAndHintFollowTheirFields) {
  ShellState state;
  state.pin_gate.active = true;
  state.pin_gate.unlock_mode = true;
  state.pin_gate.keypad = true;
  const std::string pad = ShellLayoutRml(state, false, "").PinGate();
  EXPECT_TRUE(Has(pad,
                  "data-if=\"pin_gate_biometric_key && !pin_gate_keypad_ok_shown\" "
                  "data-event-click=\"pin_gate_biometric()\""));
  EXPECT_TRUE(Has(pad, "data-if=\"!pin_gate_keypad_ok_shown && !pin_gate_biometric_key\"")) << "else the blank";
  EXPECT_TRUE(Has(pad, "data-if=\"pin_gate_biometric_kind == 'face'\" src=\"../icons/v2/face-id.svg\""));
  EXPECT_TRUE(Has(pad, "data-if=\"pin_gate_biometric_kind != 'face'\" src=\"../icons/v2/fingerprint.svg\""));
  EXPECT_TRUE(Has(pad, "data-if=\"pin_gate_biometric_hint != ''\">{{pin_gate_biometric_hint}}"));
  for (const char* icon : {"icons/v2/face-id.svg", "icons/v2/fingerprint.svg"}) {
    EXPECT_TRUE(std::filesystem::exists(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / icon)) << icon;
  }

  state.pin_gate.keypad = false;
  const std::string field = ShellLayoutRml(state, false, "").PinGate();
  EXPECT_FALSE(Has(field, "face-id.svg"));
  for (const char* kind : {"face", "touch", "fingerprint"}) {
    EXPECT_TRUE(Has(field, std::string("pin_gate_biometric_kind == '") + kind + "'")) << kind;
    EXPECT_TRUE(Has(field, Tr(std::string("pin.biometric_link.") + kind))) << kind;
  }
  EXPECT_TRUE(Has(field, "pin_gate_biometric()"));
  EXPECT_TRUE(Has(field, "{{pin_gate_biometric_hint}}"));
}

// Face / fingerprint first: the door opens with the big sensor key and "Enter PIN" -- no pad, no field.
TEST(ShellLayoutRmlTest, ABiometricFirstDoorHasOnlyTheKeyAndEnterPin) {
  ShellState state;
  state.pin_gate.active = true;
  state.pin_gate.unlock_mode = true;
  state.pin_gate.keypad = true;
  state.pin_gate.biometric_first = true;
  const std::string door = ShellLayoutRml(state, false, "").PinGate();
  EXPECT_TRUE(Has(door, "class=\"shell-pin-bio-key\" data-event-click=\"pin_gate_biometric()\""));
  EXPECT_TRUE(Has(door, "data-if=\"pin_gate_biometric_kind == 'face'\" src=\"../icons/v2/face-id.svg\""));
  EXPECT_TRUE(Has(door, "data-if=\"pin_gate_biometric_kind != 'face'\" src=\"../icons/v2/fingerprint.svg\""));
  EXPECT_TRUE(Has(door, "data-event-click=\"pin_gate_use_pin()\">" + Tr("pin.biometric_use_pin")));
  EXPECT_FALSE(Has(door, "shell-pin-keys")) << "no pad yet";
  EXPECT_FALSE(Has(door, "pin_gate_key("));
  EXPECT_FALSE(Has(door, std::string("id=\"") + ShellLayoutRml::kPinGateFieldId)) << "no field yet";
  EXPECT_TRUE(Has(door, "pin_gate_forgot_toggle()")) << "Forgot PIN stays";
}

TEST(ShellLayoutRmlTest, ThePinPadKeysAreAtLeast64dp) {
  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / "themes/components.rcss");
  std::stringstream buffer;
  buffer << in.rdbuf();
  const std::string css = buffer.str();
  const size_t key = css.find(".shell-pin-key {");
  ASSERT_NE(key, std::string::npos);
  EXPECT_EQ(css.find("width: 72dp;\n  height: 72dp;", key), css.find("width:", key));
}

TEST(ShellLayoutRmlTest, NoDialogNoPinGateNoMarkup) {
  const ShellState state{};
  const ShellLayoutRml rml(state, false, "");
  EXPECT_TRUE(rml.Dialog().empty());
  EXPECT_TRUE(rml.PinGate().empty());
  EXPECT_TRUE(rml.BottomChrome().empty());
}

} // namespace
} // namespace pbr
