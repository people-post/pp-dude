#include "view/ShellLayout.h"

#include <algorithm>
#include "view/types/Names.h"

namespace pp::dude::view {

namespace {

/** At or past `edge`: from below, only kLayoutHysteresisDp past it. */
bool PastEdge(const float width_dp, const float edge_dp, const bool past_now) {
  return width_dp >= (past_now ? edge_dp : edge_dp + ShellLayout::kLayoutHysteresisDp);
}

} // namespace

bool ShellLayout::RailAt(const float window_dp, const bool rail_now) {
  return PastEdge(window_dp, kRailFromDp, rail_now);
}

ColumnLayout ShellLayout::ColumnLayoutAt(const float column_dp, const ColumnLayout now) {
  return PastEdge(column_dp, kSplitFromDp, now == ColumnLayout::Split) ? ColumnLayout::Split : ColumnLayout::Stacked;
}

void ShellLayout::ApplyWindowWidth(ShellState& state, const float window_dp) {
  state.shell_width_dp = window_dp;
  state.rail = RailAt(window_dp, state.rail);
  state.column_width_dp = state.rail ? window_dp - kRailWidthDp : window_dp;
  // Under the rail's edge the column is always under the split's: the capsule is always stacked.
  state.column_layout = ColumnLayoutAt(state.column_width_dp, state.column_layout);
  SyncColumnLayoutString(state);
}

const char* ShellLayout::ColumnLayoutString(ColumnLayout mode) {
  return mode == ColumnLayout::Stacked ? "stacked" : "split";
}

const char* ShellLayout::NavTabString(NavTab tab) {
  if (tab == NavTab::Contacts) {
    return "contacts";
  }
  if (tab == NavTab::Sessions) {
    return "sessions";
  }
  if (tab == NavTab::Me) {
    return "me";
  }
  return "home";
}

void ShellLayout::SyncColumnLayoutString(ShellState& state) {
  state.column_layout_str = ColumnLayoutString(state.column_layout);
}

void ShellLayout::SyncNavTabString(ShellState& state) {
  state.nav_tab_str = NavTabString(state.nav_tab);
}

const char* ShellLayout::NavContentKey(NavTab tab) {
  if (tab == NavTab::Home) {
    return nullptr;
  }
  if (tab == NavTab::Contacts) {
    return "contacts";
  }
  if (tab == NavTab::Me) {
    return "settings";
  }
  return "sidebar";
}

bool ShellLayout::TabHasSecondary(NavTab tab) {
  return NavContentKey(tab) != nullptr;
}

std::string ShellLayout::StackBarView(const ShellState& state, const NavEntry* entry) {
  if (!entry) {
    const char* first = state.nav_tab == NavTab::Home ? "home" : NavContentKey(state.nav_tab);
    return first ? first : "";
  }
  switch (entry->kind) {
    case NavEntryKind::Chat:
      return "chat";
    case NavEntryKind::Page:
      return entry->page.spec.key;
    case NavEntryKind::Section:
      return entry->section;
  }
  return {};
}

const char* ShellLayout::ExpandedNavContentKey(NavTab tab) {
  return tab == NavTab::Home ? "ai_list" : NavContentKey(tab);
}

bool ShellLayout::ExpandedTabHasSecondary(NavTab tab) {
  return ExpandedNavContentKey(tab) != nullptr;
}

NavStack& ShellLayout::StackOf(ShellState& state, const NavTab tab) {
  return state.nav_stacks[static_cast<std::size_t>(tab)];
}

const NavStack& ShellLayout::StackOf(const ShellState& state, const NavTab tab) {
  return state.nav_stacks[static_cast<std::size_t>(tab)];
}

NavStack& ShellLayout::Stack(ShellState& state) {
  return StackOf(state, state.nav_tab);
}

const NavStack& ShellLayout::Stack(const ShellState& state) {
  return StackOf(state, state.nav_tab);
}

bool ShellLayout::ContactsTabShown(const ShellState& state) {
  return state.rail;
}

bool ShellLayout::ChatOpen(const ShellState& state) {
  return state.column_layout == ColumnLayout::Stacked && Stack(state).HasChat();
}

std::string ShellLayout::ColumnKey(const ShellState& state) {
  if (const NavEntry* top = Stack(state).Top()) {
    switch (top->kind) {
      case NavEntryKind::Chat:
        return "chat";
      case NavEntryKind::Page:
        return top->page.spec.key;
      case NavEntryKind::Section:
        return "settings_detail"; // a section's own pages are drawn in it (settings_detail.rml)
    }
  }
  return state.nav_tab == NavTab::Home ? "home" : "";
}

bool ShellLayout::ColumnBackShown(const ShellState& state) {
  const NavStack& stack = Stack(state);
  const NavEntry* top = stack.Top();
  return top && top->kind == NavEntryKind::Page && !(top->page.picked && stack.Entries().size() == 1);
}

bool ShellLayout::TabHoldsChats(const NavTab tab) {
  return tab == NavTab::Home || tab == NavTab::Sessions;
}

const PaneState* ShellLayout::TransientUnder(const ShellState& state) {
  return state.column_layout == ColumnLayout::Stacked ? Stack(state).PageUnderTopPage() : nullptr;
}

bool ShellLayout::TransientUnderBlank(const ShellState& state) {
  const PaneState* under = TransientUnder(state);
  return under && under->spec.key == Stack(state).TopPage()->spec.key;
}

bool ShellLayout::ChatUnderTransient(const ShellState& state) {
  return state.column_layout == ColumnLayout::Stacked && Stack(state).PageCount() == 1 && ChatOpen(state);
}

bool ShellLayout::NavPageUnderTransient(const ShellState& state) {
  return state.column_layout == ColumnLayout::Stacked && Stack(state).PageCount() == 1 && !ChatOpen(state);
}

bool ShellLayout::EntryHidesTabBar(const NavEntry& entry) {
  switch (entry.kind) {
    case NavEntryKind::Chat:
      return true;
    case NavEntryKind::Page:
      return entry.page.spec.hides_tab_bar;
    case NavEntryKind::Section:
      return false;
  }
  return false;
}

bool ShellLayout::TabBarShown(const ShellState& state) {
  if (state.rail) {
    return false;
  }
  // Settings shows the capsule on its first page only, as Chats does on its list (NV008, Hongwei 2026-12-19): a section
  // or a page pushed over it hides it, and so does a secret page.
  if (state.nav_tab == NavTab::Me && (state.secret_page_open || Stack(state).HasPages())) {
    return false;
  }
  const std::vector<NavEntry>& entries = Stack(state).Entries();
  return std::none_of(entries.begin(), entries.end(), EntryHidesTabBar);
}

float ShellLayout::CompactTabBarDp(const ShellState& state, const float bar_height_dp) {
  return TabBarShown(state) ? bar_height_dp : 0.f;
}

int ShellLayout::ClampSidebarWidthDp(int width_dp) {
  return std::clamp(width_dp, kSidebarMinWidthDp, kSidebarMaxWidthDp);
}

bool ShellLayout::AskSideIsDrawer(const float conversation_dp, const std::optional<bool> drawer_now) {
  const float boundary = static_cast<float>(kAskSideConversationMinDp);
  if (drawer_now.has_value() && *drawer_now) {
    return conversation_dp < boundary + kAskSideHysteresisDp;
  }
  return conversation_dp < boundary;
}

int ShellLayout::ClampAuxiliaryWidthDp(int width_dp) {
  return std::clamp(width_dp, kAuxiliaryMinWidthDp, kAuxiliaryMaxWidthDp);
}

bool ShellLayout::SecondaryPaneShown(const ShellState& state) {
  return state.column_layout == ColumnLayout::Split && ExpandedTabHasSecondary(state.nav_tab) &&
         !state.sidebar_collapsed;
}

bool ShellLayout::SidebarCollapsedAfterNavSelect(bool collapsed, NavTab tab) {
  return ExpandedTabHasSecondary(tab) ? false : collapsed;
}

bool ShellLayout::OpenChatSwitchesToChats(const ColumnLayout mode, const NavTab tab) {
  return mode == ColumnLayout::Stacked && (tab == NavTab::Home || tab == NavTab::Me);
}

PaneVisibility ShellLayout::WhichPanesVisible(const ShellState& state) {
  PaneVisibility vis{};
  vis.primary = true;

  if (state.column_layout == ColumnLayout::Split) {
    vis.secondary = true;
    vis.auxiliary = state.auxiliary_open;
    return vis;
  }

  const bool chat = ChatOpen(state);
  vis.compact_nav_page = !chat || state.nav_tab == NavTab::Sessions;
  vis.compact_chat_overlay = chat;
  vis.auxiliary_sheet = state.auxiliary_open;
  return vis;
}

CompactChromeLayout ShellLayout::ComputeCompactChromeLayout(const ShellConfig& config, int safe_area_top_dp,
                                                            int safe_area_bottom_dp, float titlebar_height_dp,
                                                            CompactBottomSurface bottom_surface,
                                                            bool bottom_chrome_open) {
  CompactChromeLayout layout{};
  const float safe_top = static_cast<float>(std::max(0, safe_area_top_dp));
  const float safe_bottom = static_cast<float>(std::max(0, safe_area_bottom_dp));
  const float titlebar = std::max(0.f, titlebar_height_dp);
  // Edge-to-edge at the top: body stays at top:0 so theme background shows under
  // the status bar; content_top_dp insets #shell-root / chrome instead.
  // Desktop adds the custom title bar height into content_top_dp.
  // Bottom still shrinks the body for home indicator / IME; chrome sits at the
  // bottom of that rect and content only needs nav-height padding.
  layout.shell_top_dp = 0.f;
  layout.content_top_dp = safe_top + titlebar;
  // Without a keyboard, the bottom surface paints down through the home-indicator strip: the document goes full-bleed
  // and the surface pads itself by the inset. With a keyboard up the body still goes full-bleed (so the theme background
  // paints behind the keyboard, not the window's black clear colour) and the keyboard inset lifts #shell-root instead.
  const bool keyboard = safe_area_bottom_dp >= kImeLatchMinDp;
  const bool covers_strip = bottom_surface != CompactBottomSurface::None && !keyboard;
  layout.shell_bottom_dp = (covers_strip || keyboard) ? 0.f : safe_bottom;
  layout.content_bottom_inset_dp = keyboard ? safe_bottom : 0.f;
  layout.bottom_surface_padding_dp = covers_strip ? safe_bottom : 0.f;
  const float tab_bar_inset = bottom_surface == CompactBottomSurface::TabBar ? layout.bottom_surface_padding_dp : 0.f;
  // Keyboard up, or an emoji/attachment bottom sheet open, over a tab-bar page: hide the tab bar and stop reserving its
  // height, so the content (and its docked composer) sits right above the keyboard / panel that covers where the bar
  // was, instead of being squeezed above a floating bar (Kenneth 2026-11-05). bottom_chrome_open is the emoji/attachment
  // panel, whose own inset is zeroed at the call site, so it is passed in separately from the keyboard inset.
  layout.tab_bar_hidden = (keyboard || bottom_chrome_open) && bottom_surface == CompactBottomSurface::TabBar;
  layout.content_padding_bottom_dp = layout.tab_bar_hidden ? 0.f : config.compact_nav_height_dp + tab_bar_inset;
  layout.chrome_bottom_dp = 0.f;
  layout.sheet_bottom_dp = config.compact_nav_height_dp + tab_bar_inset;
  layout.chrome_horizontal_inset_dp = config.compact_nav_horizontal_inset_dp;
  if (bottom_surface != CompactBottomSurface::None) {
    // The bar the toast must clear: tab bar, or the composer's one-line height (DESIGN-pp-ui 8.5); a pushed
    // page has none, nor has Settings without its bar. The body no longer shrinks for the keyboard, so the
    // toast (anchored to the body bottom) adds the keyboard inset to stay above it.
    constexpr float kComposerMinHeightDp = 52.f;
    constexpr float kToastGapDp = 12.f;
    const float bar = layout.tab_bar_hidden                              ? 0.f
                      : bottom_surface == CompactBottomSurface::TabBar   ? config.compact_nav_height_dp
                      : bottom_surface == CompactBottomSurface::Composer ? kComposerMinHeightDp
                                                                         : 0.f;
    layout.toast_bottom_dp = layout.content_bottom_inset_dp + layout.bottom_surface_padding_dp + bar + kToastGapDp;
  }
  return layout;
}

void ShellLayout::ExtendExpandedToWindowBottom(CompactChromeLayout& layout, int safe_area_bottom_dp) {
  const float safe_bottom = static_cast<float>(std::max(0, safe_area_bottom_dp));
  layout.shell_bottom_dp = 0.f;
  layout.content_bottom_inset_dp = std::max(layout.content_bottom_inset_dp, safe_bottom);
}

bool ShellLayout::PinGatePayloadTooBigToRender(bool phrase_flow, size_t payload_len) {
  // A normal 24-word recovery phrase is well under this; anything larger is a transfer code dropped in the wrong box.
  constexpr size_t kPinGateRenderMax = 512;
  return (!phrase_flow && payload_len > 0) || payload_len > kPinGateRenderMax;
}

} // namespace pp::dude::view
