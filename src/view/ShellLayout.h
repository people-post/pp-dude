#pragma once

#include "view/ShellTypes.h"

#include <optional>
#include <string>
#include "view/types/Names.h"

namespace pp::dude::view {

struct ShellLayout {
  /**
   * The widths (projects/adaptive-layout AL001, AL003). The window has the tab rail from kRailFromDp, the capsule under
   * it; the column (the window beside the rail) is split from kSplitFromDp, stacked under it. Each edge switches at
   * once on the way down and only kLayoutHysteresisDp past it on the way up, so a width on an edge does not flap.
   */
  static constexpr float kRailFromDp = 600.f;
  static constexpr float kRailWidthDp = 64.f;
  static constexpr float kSplitFromDp = 700.f;
  static constexpr float kLayoutHysteresisDp = 8.f;
  /** The window has the rail at `window_dp`; `rail_now`: it has it now. */
  static bool RailAt(float window_dp, bool rail_now);
  /** The column's presentation at `column_dp`; `now`: the presentation now. */
  static ColumnLayout ColumnLayoutAt(float column_dp, ColumnLayout now);
  /** The window's rail and its column's presentation, and the column's width, from the window's width. */
  static void ApplyWindowWidth(ShellState& state, float window_dp);
  static const char* ColumnLayoutString(ColumnLayout mode);
  static const char* NavTabString(NavTab tab);
  static void SyncColumnLayoutString(ShellState& state);
  static void SyncNavTabString(ShellState& state);
  static PaneVisibility WhichPanesVisible(const ShellState& state);
  static const char* NavContentKey(NavTab tab);
  static bool TabHasSecondary(NavTab tab);
  /** The list column of a tab in the wide layout: NavContentKey's, and for AI (Home) the AI conversations ("ai_list"),
   *  which the phone shows in a drawer. The phone layout keeps NavContentKey (Home has no list there). */
  static const char* ExpandedNavContentKey(NavTab tab);
  static bool ExpandedTabHasSecondary(NavTab tab);
  /** The shown tab's stack (ShellState::nav_stacks), and any tab's. */
  static NavStack& Stack(ShellState& state);
  static const NavStack& Stack(const ShellState& state);
  static NavStack& StackOf(ShellState& state, NavTab tab);
  static const NavStack& StackOf(const ShellState& state, NavTab tab);
  /** Phones: the shown tab's stack has the chat. */
  static bool ChatOpen(const ShellState& state);
  /** The Contacts tab is there: with the rail (AL007); the capsule pushes the contacts page instead (NV006). */
  static bool ContactsTabShown(const ShellState& state);
  /**
   * The wide layout's detail column: the view of the shown stack's top entry (a pushed page's key, "settings_detail" for
   * a settings section, "chat"), else the tab's first page ("home" on Home; "" is the empty state of the other tabs).
   */
  static std::string ColumnKey(const ShellState& state);
  /** The wide column has a back: its top is a pushed page, unless it is a list's pick with nothing under it. */
  static bool ColumnBackShown(const ShellState& state);
  /** The view a stack's bar shows the items of (projects/nav-stacks § 3): `entry`'s, or with none the tab's first page's
   *  (Home: "home", else NavContentKey). A chat is "chat", a pushed page its key, a settings section its name. */
  static std::string StackBarView(const ShellState& state, const NavEntry* entry);
  /** Phones: the tabs whose stacks hold a chat (Home its AI chat, Chats any); Me has none (projects/nav-stacks NV007). */
  static bool TabHoldsChats(NavTab tab);
  /**
   * Phones: the pushed page drawn under the top one, so a push and a swipe back show it drifting beside (Slide::Push);
   * null when there is none. With the top's key it is drawn blank (TransientUnderBlank).
   */
  static const PaneState* TransientUnder(const ShellState& state);
  /**
   * The page under the top one has the top's key (Add members over the member list, a person's page over another's):
   * one view has one model, which shows the top page, so the page under is drawn without its content.
   */
  static bool TransientUnderBlank(const ShellState& state);
  /** Phones: the chat is drawn under the first pushed page (a page pushed over a chat), drifted and dimmed. */
  static bool ChatUnderTransient(const ShellState& state);
  /** Phones: the tab's own page (Home, Chats, Me) is drawn under the first pushed page when no chat is, drifted and
   *  dimmed; the tab bar stays over both. */
  static bool NavPageUnderTransient(const ShellState& state);
  /** Whether the tab bar shows over this entry and over anything pushed on it (projects/nav-stacks NV008): not over a
   *  chat (its composer is at the bottom), nor over a page whose description says so (`PaneSpec::hides_tab_bar`). */
  static bool EntryHidesTabBar(const NavEntry& entry);
  /** The capsule shows over the shown stack: no entry on it hides the bar (EntryHidesTabBar), and on Settings only its
   *  first page (no section, no page pushed, no secret page open). Over a pushed page it is drawn above the page, which
   *  ends above it. False with the rail. */
  static bool TabBarShown(const ShellState& state);
  /** Height of the phone tab bar now: `bar_height_dp` where it shows (TabBarShown), else 0. */
  static float CompactTabBarDp(const ShellState& state, float bar_height_dp = ShellConfig{}.compact_nav_height_dp);

  static constexpr int kSidebarMinWidthDp = 280;
  static constexpr int kSidebarMaxWidthDp = 480;
  static constexpr int kSidebarDefaultWidthDp = 320;
  static int ClampSidebarWidthDp(int width_dp);
  static constexpr int kAuxiliaryMinWidthDp = 280;
  static constexpr int kAuxiliaryMaxWidthDp = 640;
  static constexpr int kAuxiliaryDefaultWidthDp = 320;
  static int ClampAuxiliaryWidthDp(int width_dp);
  /** The ask-AI side panel's width, and the narrowest the conversation may get beside it (DEV/DESIGN-desktop-ui.md). */
  static constexpr int kAskSideWidthDp = 340;
  /** The least height an ask-AI drawer is open at: its header (64dp), the privacy line (18dp) and the composer as laid
   *  out (164dp), and a little of the conversation. Less room than this and it is not open as a drawer at all. */
  static constexpr int kAskSideDrawerMinHeightDp = 260;
  static constexpr int kAskSideConversationMinDp = 420;
  /** Re-evaluated live, the mode changes only once the room is this far past the boundary (no flapping at +-1dp). */
  static constexpr float kAskSideHysteresisDp = 8.f;
  /**
   * Beside the conversation, or a drawer over it. `conversation_dp` is the width the conversation column would have
   * with the panel beside it, the list column at its narrowest (the shell derives it from the row, never from a pane
   * whose width this decision changes). `drawer_now`: the mode shown now, nullopt when the panel is just opening.
   * Opening: beside from the boundary itself. Shown beside: stays while the room holds. Shown as a drawer: goes beside
   * only kAskSideHysteresisDp past the boundary.
   */
  static bool AskSideIsDrawer(float conversation_dp, std::optional<bool> drawer_now);
  /** Expanded layout, tab has a secondary pane, and the user has not collapsed it. */
  static bool SecondaryPaneShown(const ShellState& state);
  /** Collapsed flag after the user picks `tab` in the nav rail: tabs with a secondary pane re-expand it. */
  static bool SidebarCollapsedAfterNavSelect(bool collapsed, NavTab tab);
  /** A chat picked on the phone's Home (the "New messages" widget) or Settings opens from the Chats tab, as if picked in
   *  the Chats list: the chat overlay only opens over Chats, and its back lands on that list (an AI chat picked on Home
   *  stays there: the caller's choice). */
  static bool OpenChatSwitchesToChats(ColumnLayout mode, NavTab tab);
  /** B166/B167: a paste too big to render freezes the RmlUi textarea, so it is kept in the model but hidden. A
   *  transfer code (the !phrase flow) is always hidden once pasted; the phrase box hides only an over-long paste and
   *  keeps a normal 24-word recovery phrase visible. `payload_len` is the pasted length in bytes. */
  static bool PinGatePayloadTooBigToRender(bool phrase_flow, size_t payload_len);
  /** A bottom inset at or above this is the on-screen keyboard (not the home indicator alone). */
  static constexpr int kImeLatchMinDp = 120;
  static CompactChromeLayout ComputeCompactChromeLayout(
      const ShellConfig& config, int safe_area_top_dp, int safe_area_bottom_dp, float titlebar_height_dp = 0.f,
      CompactBottomSurface bottom_surface = CompactBottomSurface::None, bool bottom_chrome_open = false);
  /** The wide layout on a touch device (iPad): a bottom safe-area inset (home indicator; on an iPad window the
   *  system's rounded bottom edge) must not shrink the document, or the window's black clear colour shows as a band
   *  under the page. The document runs to the window's bottom edge and #shell-root clears the inset instead (the
   *  keyboard branch of ComputeCompactChromeLayout does the same). No inset (desktop): nothing changes. */
  static void ExtendExpandedToWindowBottom(CompactChromeLayout& layout, int safe_area_bottom_dp);
};

} // namespace pp::dude::view
