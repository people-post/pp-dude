#include "view/shell/ShellFeedback.h"
#include "view/shell/ShellHost.h"
#include "view/shell/ShellLayoutRml.h"
#include "view/ShellInterruption.h"
#include "view/ShellLayout.h"
#include "view/shell/ShellHostPorts.h"
#include "view/shell/WindowTitle.h"
#include "view/ShellTypes.h"
#include "run_log_sentinel_capture.h"

#include <ui/base/SystemInterface.h>

#include "core/crypto/LinkHandshake.h"
#include "present/PinGateController.h"
#include "i18n/LocalizationService.h"
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

/** The window's rail and its column's presentation after the window narrows or widens to each of `widths_dp`. */
using namespace pbr;

std::vector<std::pair<bool, ColumnLayout>> WidthsWalk(const std::vector<float>& widths_dp) {
  ShellState state{};
  std::vector<std::pair<bool, ColumnLayout>> out;
  for (const float width_dp : widths_dp) {
    ShellLayout::ApplyWindowWidth(state, width_dp);
    out.emplace_back(state.rail, state.column_layout);
  }
  return out;
}

} // namespace

// adaptive-layout AL001 / AL003: the capsule under 600dp, the rail from it; the column beside the 64dp rail is split
// from 700dp (a 764dp window). Each edge switches at once on the way down, 8dp past it on the way up.
TEST(ShellLayoutWidthsTest, TheWindowPicksTheRailAndTheColumnPicksSplit) {
  constexpr auto kSplit = ColumnLayout::Split;
  constexpr auto kStacked = ColumnLayout::Stacked;
  using Walk = std::vector<std::pair<bool, ColumnLayout>>;
  EXPECT_EQ(
      WidthsWalk({1280.f, 764.f, 763.f, 600.f, 599.f, 390.f}),
      (Walk{{true, kSplit}, {true, kSplit}, {true, kStacked}, {true, kStacked}, {false, kStacked}, {false, kStacked}}))
      << "narrowing: the list goes at 763dp, the rail at 599dp";
  EXPECT_EQ(WidthsWalk({390.f, 600.f, 607.f, 608.f, 764.f, 771.f, 772.f}), (Walk{{false, kStacked},
                                                                                 {false, kStacked},
                                                                                 {false, kStacked},
                                                                                 {true, kStacked},
                                                                                 {true, kStacked},
                                                                                 {true, kStacked},
                                                                                 {true, kSplit}}))
      << "widening: the rail from 608dp, the list from 772dp";
  EXPECT_EQ(WidthsWalk({744.f}), (Walk{{true, kStacked}})) << "an iPad mini in portrait";
  EXPECT_EQ(WidthsWalk({820.f}), (Walk{{true, kSplit}})) << "other iPads in portrait";

  ShellState state{};
  ShellLayout::ApplyWindowWidth(state, 700.f);
  EXPECT_FLOAT_EQ(state.column_width_dp, 636.f) << "the window beside the rail";
  EXPECT_EQ(state.column_layout_str, ui::String("stacked"));
  ShellLayout::ApplyWindowWidth(state, 390.f);
  EXPECT_FLOAT_EQ(state.column_width_dp, 390.f) << "the whole window over the capsule";
}

TEST(ShellHostTest, LayoutInterruptionAndFeedbackBehavior) {
  using namespace pbr;

  EXPECT_EQ(ShellLayout::NavTabString(NavTab::Home), std::string("home"));
  EXPECT_EQ(ShellLayout::NavContentKey(NavTab::Home), nullptr);
  EXPECT_FALSE(ShellLayout::TabHasSecondary(NavTab::Home));
  EXPECT_TRUE(ShellLayout::TabHasSecondary(NavTab::Sessions));
  EXPECT_EQ(ShellLayout::NavContentKey(NavTab::Sessions), std::string("sidebar"));
  EXPECT_EQ(ShellLayout::NavContentKey(NavTab::Contacts), std::string("contacts"));

  ShellState expanded{};
  expanded.column_layout = ColumnLayout::Split;
  expanded.rail = true;
  expanded.auxiliary_open = true;
  const PaneVisibility expanded_vis = ShellLayout::WhichPanesVisible(expanded);
  EXPECT_TRUE(expanded_vis.primary);
  EXPECT_TRUE(expanded_vis.secondary);
  EXPECT_TRUE(expanded_vis.auxiliary);
  EXPECT_FALSE(expanded_vis.compact_nav_page);
  EXPECT_FALSE(expanded_vis.compact_chat_overlay);
  EXPECT_FALSE(expanded_vis.auxiliary_sheet);

  ShellState compact{};
  compact.column_layout = ColumnLayout::Stacked;
  compact.rail = false;
  ShellLayout::Stack(compact).OpenChat();
  compact.auxiliary_open = true;
  const PaneVisibility compact_vis = ShellLayout::WhichPanesVisible(compact);
  EXPECT_TRUE(compact_vis.primary);
  EXPECT_FALSE(compact_vis.secondary);
  EXPECT_FALSE(compact_vis.auxiliary);
  EXPECT_FALSE(compact_vis.compact_nav_page);
  EXPECT_TRUE(compact_vis.compact_chat_overlay);
  EXPECT_TRUE(compact_vis.auxiliary_sheet);

  ShellState compact_nav{};
  compact_nav.column_layout = ColumnLayout::Stacked;
  compact_nav.rail = false;
  const PaneVisibility compact_nav_vis = ShellLayout::WhichPanesVisible(compact_nav);
  EXPECT_TRUE(compact_nav_vis.compact_nav_page);
  EXPECT_FALSE(compact_nav_vis.compact_chat_overlay);

  ShellState dialog_state{};
  dialog_state.dialog.active = true;
  EXPECT_EQ(ShellInterruption::Top(dialog_state), InterruptionKind::Dialog);

  ShellState overlay_state{};
  overlay_state.overlay_stack.push_back({1, OverlayKind::Generic, "dialog", "views/dialog.rml", {}});
  EXPECT_EQ(ShellInterruption::Top(overlay_state), InterruptionKind::OverlayLayer);

  ShellState transient_state{};
  PaneState transient_pane;
  transient_pane.spec.key = "settings";
  transient_pane.id = 1;
  ShellLayout::Stack(transient_state).PushPage(transient_pane);
  EXPECT_EQ(ShellInterruption::Top(transient_state), InterruptionKind::Transient);

  ShellState chat_overlay_state{};
  chat_overlay_state.column_layout = ColumnLayout::Stacked;
  chat_overlay_state.rail = false;
  ShellLayout::Stack(chat_overlay_state).OpenChat();
  EXPECT_EQ(ShellInterruption::Top(chat_overlay_state), InterruptionKind::CompactChatOverlay);

  ShellState compact_me_tab{};
  compact_me_tab.column_layout = ColumnLayout::Stacked;
  compact_me_tab.rail = false;
  compact_me_tab.nav_tab = NavTab::Me;
  EXPECT_EQ(ShellInterruption::Top(compact_me_tab), InterruptionKind::None);

  // A chat kept on another tab's stack is not the top on Settings: Settings' page is.
  ShellState chat_under_me = chat_overlay_state; // the chat on the AI page's stack
  chat_under_me.nav_tab = NavTab::Me;
  EXPECT_FALSE(ShellLayout::ChatOpen(chat_under_me));
  EXPECT_EQ(ShellInterruption::Top(chat_under_me), InterruptionKind::None);
  const PaneVisibility under_me_vis = ShellLayout::WhichPanesVisible(chat_under_me);
  EXPECT_TRUE(under_me_vis.compact_nav_page);
  EXPECT_FALSE(under_me_vis.compact_chat_overlay);
  EXPECT_FALSE(ProjectShellChromeSnapshot(chat_under_me).compact_chat_open) << "not on screen";

  ShellState compact_base{};
  compact_base.column_layout = ColumnLayout::Stacked;
  compact_base.rail = false;
  EXPECT_EQ(ShellInterruption::ResolveFrostSurface(compact_base), CompactChromeFrostSurface::StackBar);

  ShellState compact_chat_frost = compact_base;
  ShellLayout::Stack(compact_chat_frost).OpenChat();
  EXPECT_EQ(ShellInterruption::ResolveFrostSurface(compact_chat_frost), CompactChromeFrostSurface::StackBar);

  ShellState compact_aux_frost = compact_base;
  compact_aux_frost.auxiliary_open = true;
  EXPECT_EQ(ShellInterruption::ResolveFrostSurface(compact_aux_frost), CompactChromeFrostSurface::AuxiliarySheetChrome);

  ShellState compact_me_frost = compact_base;
  compact_me_frost.nav_tab = NavTab::Me;
  EXPECT_EQ(ShellInterruption::ResolveFrostSurface(compact_me_frost), CompactChromeFrostSurface::StackBar);

  ShellState compact_transient_frost = compact_base;
  ShellLayout::Stack(compact_transient_frost).PushPage(transient_pane);
  EXPECT_EQ(ShellInterruption::ResolveFrostSurface(compact_transient_frost), CompactChromeFrostSurface::StackBar);

  // Two bar positions, one frosted surface each: the stack bar (every page's top bar, NV001) and the tab bar; the chat
  // view blurs only the stack bar over it.
  EXPECT_EQ(ShellInterruption::ResolveFrost(compact_chat_frost).top, CompactChromeFrostSurface::StackBar);
  EXPECT_EQ(ShellInterruption::ResolveFrost(compact_chat_frost).bottom, CompactChromeFrostSurface::None)
      << "the composer floats on a clear bar: no bottom frost in the chat view";
  EXPECT_EQ(ShellInterruption::ResolveFrost(compact_base).bottom, CompactChromeFrostSurface::BottomNav);
  EXPECT_EQ(ShellInterruption::ResolveFrost(compact_aux_frost).bottom, CompactChromeFrostSurface::None);
  EXPECT_EQ(ShellInterruption::ResolveFrost(compact_transient_frost).bottom, CompactChromeFrostSurface::BottomNav)
      << "the tab bar over a pushed page (NV008)";
  EXPECT_EQ(ShellInterruption::ResolveFrost(compact_transient_frost).top, CompactChromeFrostSurface::StackBar);
  ShellState page_over_chat = compact_chat_frost;
  ShellLayout::Stack(page_over_chat).PushPage(transient_pane);
  EXPECT_EQ(ShellInterruption::ResolveFrost(page_over_chat).bottom, CompactChromeFrostSurface::None)
      << "a page pushed over a chat has no tab bar; the composer under it does not blur";

  // Settings keeps the tab bar on its first page only (NV008, amended): a page pushed on it has the stack bar on top and
  // nothing at the bottom.
  PaneState settings_page;
  settings_page.spec.key = "contact_detail";
  ShellState compact_settings_frost = compact_me_frost;
  ShellLayout::Stack(compact_settings_frost).PushPage(settings_page);
  EXPECT_EQ(ShellInterruption::ResolveFrost(compact_settings_frost).top, CompactChromeFrostSurface::StackBar);
  EXPECT_EQ(ShellInterruption::ResolveFrost(compact_settings_frost).bottom, CompactChromeFrostSurface::None);
  compact_settings_frost.secret_page_open = true;
  EXPECT_EQ(ShellInterruption::ResolveFrost(compact_settings_frost).bottom, CompactChromeFrostSurface::None)
      << "a secret page has no bar";
  ShellState compact_contacts_frost = compact_me_frost;
  settings_page.spec.key = "contacts";
  settings_page.spec.hides_tab_bar = true;
  ShellLayout::Stack(compact_contacts_frost).PushPage(settings_page);
  EXPECT_EQ(ShellInterruption::ResolveFrost(compact_contacts_frost).bottom, CompactChromeFrostSurface::None)
      << "a page that hides the tab bar";

  ShellState compact_dialog_frost = compact_base;
  compact_dialog_frost.dialog.active = true;
  EXPECT_EQ(ShellInterruption::ResolveFrostSurface(compact_dialog_frost), CompactChromeFrostSurface::None);

  ShellState expanded_base{};
  expanded_base.column_layout = ColumnLayout::Split;
  expanded_base.rail = true;
  EXPECT_EQ(ShellInterruption::ResolveFrostSurface(expanded_base), CompactChromeFrostSurface::WidePaneHeader)
      << "the wide layout frosts its conversation header strip (wide_frost_layout_test)";
  ShellState compact_dialog_over_chat = compact_chat_frost;
  compact_dialog_over_chat.dialog.active = true;
  EXPECT_EQ(ShellInterruption::ResolveFrost(compact_dialog_over_chat).top, CompactChromeFrostSurface::None);
  EXPECT_EQ(ShellInterruption::ResolveFrost(compact_dialog_over_chat).bottom, CompactChromeFrostSurface::None);
  EXPECT_EQ(ShellInterruption::ResolveFrost(expanded_base).bottom, CompactChromeFrostSurface::WideComposer);

  ShellState toast_state{};
  ShellFeedback::ShowToast(toast_state, "Hello", ToastDuration::Short, 1000.f);
  EXPECT_EQ(toast_state.toasts.size(), 1U);
  ShellFeedback::ExpireToasts(toast_state, 5000.f);
  EXPECT_TRUE(toast_state.toasts.empty());

  // The rail keeps 3 s (Short) / 6 s (Long); the capsule: 2 s for both, and a new pill replaces the old one.
  ShellState desk_toasts{};
  ShellFeedback::ShowToast(desk_toasts, "Desk", ToastDuration::Short, 1000.f);
  EXPECT_FLOAT_EQ(desk_toasts.toasts.back().expires_at_ms, 4000.f);
  ShellFeedback::ShowToast(desk_toasts, "Desk long", ToastDuration::Long, 1000.f);
  EXPECT_FLOAT_EQ(desk_toasts.toasts.back().expires_at_ms, 7000.f);
  ShellState phone_toasts{};
  phone_toasts.column_layout = ColumnLayout::Stacked;
  phone_toasts.rail = false;
  ShellFeedback::ShowToast(phone_toasts, "One", ToastDuration::Long, 1000.f);
  EXPECT_FLOAT_EQ(phone_toasts.toasts.back().expires_at_ms, 3000.f);
  ShellFeedback::ShowToast(phone_toasts, "Two", ToastDuration::Short, 2500.f);
  ASSERT_EQ(phone_toasts.toasts.size(), 1U);
  EXPECT_FLOAT_EQ(phone_toasts.toasts.back().expires_at_ms, 4500.f);

  // The rail beside a stacked column (600-763dp) keeps the rail's feedback: the display picks it (AL008).
  ShellState rail_stacked{};
  rail_stacked.rail = true;
  rail_stacked.column_layout = ColumnLayout::Stacked;
  ShellFeedback::ShowToast(rail_stacked, "One", ToastDuration::Long, 1000.f);
  ShellFeedback::ShowToast(rail_stacked, "Two", ToastDuration::Short, 1000.f);
  EXPECT_EQ(rail_stacked.toasts.size(), 2U);
  EXPECT_FLOAT_EQ(rail_stacked.toasts.front().expires_at_ms, 7000.f);
  ShellFeedback::ShowBanner(rail_stacked, "Offline", 1000.f);
  EXPECT_STREQ(rail_stacked.banner_message.c_str(), "Offline");

  // The capsule: an app-level error is the bottom pill, never a top banner.
  ShellFeedback::ShowBanner(phone_toasts, "Invalid API key", 1000.f);
  EXPECT_TRUE(phone_toasts.banner_message.empty());
  EXPECT_STREQ(phone_toasts.toasts.back().message.c_str(), "Invalid API key");
  ShellFeedback::ShowStickyBanner(phone_toasts, "Still wrong");
  // A sticky notice (connecting, client compat, call) stays a persistent banner on phones.
  EXPECT_STREQ(phone_toasts.banner_message.c_str(), "Still wrong");
  EXPECT_STREQ(phone_toasts.toasts.back().message.c_str(), "Invalid API key");
  ShellFeedback::DismissBanner(phone_toasts);
  EXPECT_TRUE(phone_toasts.banner_message.empty()) << "dismiss_banner clears a sticky banner on the phone too";

  ShellFeedback::ShowBanner(toast_state, "Offline");
  EXPECT_FALSE(toast_state.banner_message.empty());
  ShellFeedback::DismissBanner(toast_state);
  EXPECT_TRUE(toast_state.banner_message.empty());

  // Banners take themselves down after kBannerTtlMs (Kenneth 2026-10-19: nobody wants to hunt for the ×),
  // and the idle loop must know when to wake for that.
  ShellFeedback::ShowBanner(toast_state, "Offline", 1000.f);
  EXPECT_FALSE(ShellFeedback::ExpireBanner(toast_state, 1000.f + ShellFeedback::kBannerTtlMs - 1.f));
  EXPECT_FALSE(toast_state.banner_message.empty());
  EXPECT_GT(ShellFeedback::SecondsUntilNextFeedbackExpiry(toast_state, 1000.f), 0.0);
  EXPECT_TRUE(ShellFeedback::ExpireBanner(toast_state, 1000.f + ShellFeedback::kBannerTtlMs));
  EXPECT_TRUE(toast_state.banner_message.empty());
  EXPECT_FALSE(ShellFeedback::ExpireBanner(toast_state, 1e9f));
  EXPECT_LT(ShellFeedback::SecondsUntilNextFeedbackExpiry(toast_state, 1000.f), 0.0);

  const ShellConfig config{};
  const float bar = config.compact_nav_height_dp;
  const CompactChromeLayout no_inset = ShellLayout::ComputeCompactChromeLayout(config, 0, 0);
  EXPECT_FLOAT_EQ(no_inset.shell_top_dp, 0.f);
  EXPECT_FLOAT_EQ(no_inset.content_top_dp, 0.f);
  EXPECT_FLOAT_EQ(no_inset.shell_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(no_inset.content_padding_bottom_dp, bar);
  EXPECT_FLOAT_EQ(no_inset.chrome_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(no_inset.sheet_bottom_dp, bar);
  EXPECT_FLOAT_EQ(no_inset.chrome_horizontal_inset_dp, 0.f);

  const CompactChromeLayout with_inset = ShellLayout::ComputeCompactChromeLayout(config, 47, 34);
  // Body stays edge-to-edge at the top; content_top carries the status-bar inset.
  EXPECT_FLOAT_EQ(with_inset.shell_top_dp, 0.f);
  EXPECT_FLOAT_EQ(with_inset.content_top_dp, 47.f);
  EXPECT_FLOAT_EQ(with_inset.shell_bottom_dp, 34.f);
  EXPECT_FLOAT_EQ(with_inset.content_padding_bottom_dp, bar);
  EXPECT_FLOAT_EQ(with_inset.chrome_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(with_inset.sheet_bottom_dp, bar);

  // Keyboard up with no bottom surface: the body stays full-bleed (0) so its background paints behind the keyboard,
  // and the keyboard inset lifts the content via #shell-root instead of shrinking the body.
  const CompactChromeLayout with_keyboard = ShellLayout::ComputeCompactChromeLayout(config, 47, 336);
  EXPECT_FLOAT_EQ(with_keyboard.shell_top_dp, 0.f);
  EXPECT_FLOAT_EQ(with_keyboard.content_top_dp, 47.f);
  EXPECT_FLOAT_EQ(with_keyboard.shell_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(with_keyboard.content_bottom_inset_dp, 336.f);
  EXPECT_FLOAT_EQ(with_keyboard.content_padding_bottom_dp, bar);

  // Phone: the tab bar paints down through the home-indicator strip (document full-bleed, bar pads by the inset).
  const CompactChromeLayout tab_bar =
      ShellLayout::ComputeCompactChromeLayout(config, 47, 34, 0.f, CompactBottomSurface::TabBar);
  EXPECT_FLOAT_EQ(tab_bar.shell_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(tab_bar.bottom_surface_padding_dp, 34.f);
  EXPECT_FLOAT_EQ(tab_bar.content_padding_bottom_dp, bar + 34.f);
  EXPECT_FLOAT_EQ(tab_bar.sheet_bottom_dp, bar + 34.f);
  EXPECT_FLOAT_EQ(tab_bar.chrome_bottom_dp, 0.f);

  const CompactChromeLayout tab_bar_no_inset =
      ShellLayout::ComputeCompactChromeLayout(config, 0, 0, 0.f, CompactBottomSurface::TabBar);
  EXPECT_FLOAT_EQ(tab_bar_no_inset.shell_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(tab_bar_no_inset.bottom_surface_padding_dp, 0.f);
  EXPECT_FLOAT_EQ(tab_bar_no_inset.content_padding_bottom_dp, bar);
  EXPECT_FALSE(tab_bar_no_inset.tab_bar_hidden);

  // Keyboard up over a tab-bar page: the tab bar is hidden (the keyboard covers it) and its height is no longer
  // reserved, so the content sits right above the keyboard instead of squeezed above a floating bar. The body stays
  // full-bleed (shell_bottom 0) so its background paints behind the keyboard; the keyboard inset lifts #shell-root.
  const CompactChromeLayout tab_bar_keyboard =
      ShellLayout::ComputeCompactChromeLayout(config, 47, 336, 0.f, CompactBottomSurface::TabBar);
  EXPECT_FLOAT_EQ(tab_bar_keyboard.shell_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(tab_bar_keyboard.content_bottom_inset_dp, 336.f);
  EXPECT_FLOAT_EQ(tab_bar_keyboard.bottom_surface_padding_dp, 0.f);
  EXPECT_TRUE(tab_bar_keyboard.tab_bar_hidden);
  EXPECT_FLOAT_EQ(tab_bar_keyboard.content_padding_bottom_dp, 0.f);

  // Emoji / attachment panel open over a tab-bar page (bottom_chrome_open): its own inset is zeroed at the call site,
  // so no keyboard is detected, but the tab bar still hides so the panel sits right under the docked composer.
  const CompactChromeLayout tab_bar_bottom_chrome = ShellLayout::ComputeCompactChromeLayout(
      config, 47, 0, 0.f, CompactBottomSurface::TabBar, /*bottom_chrome_open=*/true);
  EXPECT_TRUE(tab_bar_bottom_chrome.tab_bar_hidden);
  EXPECT_FLOAT_EQ(tab_bar_bottom_chrome.content_padding_bottom_dp, 0.f);

  // Chat overlay (no tab bar): the composer pads by the inset; nothing is added to the nav padding.
  const CompactChromeLayout composer =
      ShellLayout::ComputeCompactChromeLayout(config, 47, 34, 0.f, CompactBottomSurface::Composer);
  EXPECT_FLOAT_EQ(composer.shell_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(composer.bottom_surface_padding_dp, 34.f);
  EXPECT_FLOAT_EQ(composer.content_padding_bottom_dp, bar);
  const CompactChromeLayout composer_keyboard =
      ShellLayout::ComputeCompactChromeLayout(config, 47, 336, 0.f, CompactBottomSurface::Composer);
  EXPECT_FLOAT_EQ(composer_keyboard.shell_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(composer_keyboard.content_bottom_inset_dp, 336.f);
  EXPECT_FLOAT_EQ(composer_keyboard.bottom_surface_padding_dp, 0.f);

  // Phone toast pill: just above the tab bar / composer / keyboard; none on desktop. With a keyboard up the body no
  // longer shrinks, so the toast adds the keyboard inset to clear it (and a tab bar that is not drawn is not there to clear).
  EXPECT_FLOAT_EQ(with_inset.toast_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(tab_bar.toast_bottom_dp, 34.f + bar + 12.f);
  EXPECT_FLOAT_EQ(tab_bar_keyboard.toast_bottom_dp, 336.f + 12.f);         // tab bar hidden; inset clears the keyboard
  EXPECT_FLOAT_EQ(composer_keyboard.toast_bottom_dp, 336.f + 52.f + 12.f); // above the composer, above the keyboard
  EXPECT_FLOAT_EQ(composer.toast_bottom_dp, 34.f + 52.f + 12.f);
  EXPECT_FLOAT_EQ(
      ShellLayout::ComputeCompactChromeLayout(config, 47, 34, 0.f, CompactBottomSurface::Page).toast_bottom_dp,
      34.f + 12.f);

  const CompactChromeLayout page =
      ShellLayout::ComputeCompactChromeLayout(config, 47, 34, 0.f, CompactBottomSurface::Page);
  EXPECT_FLOAT_EQ(page.shell_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(page.bottom_surface_padding_dp, 34.f);

  const CompactChromeLayout with_titlebar = ShellLayout::ComputeCompactChromeLayout(config, 0, 0, 36.f);
  EXPECT_FLOAT_EQ(with_titlebar.shell_top_dp, 0.f);
  EXPECT_FLOAT_EQ(with_titlebar.content_top_dp, 36.f);
  EXPECT_FLOAT_EQ(with_titlebar.shell_bottom_dp, 0.f);

  const CompactChromeLayout titlebar_and_safe = ShellLayout::ComputeCompactChromeLayout(config, 47, 34, 36.f);
  EXPECT_FLOAT_EQ(titlebar_and_safe.content_top_dp, 83.f);
  EXPECT_FLOAT_EQ(titlebar_and_safe.shell_bottom_dp, 34.f);
}

// The close-button dialog: three choices; Cancel is "not confirmed" and runs neither the confirm nor the middle one.
TEST(ShellHostTest, ThreeButtonDialogRoutesEachChoiceAndCancelDoesNothing) {
  pbr::ShellState state{};
  int confirmed = 0;
  int alt = 0;
  bool alt_remember = false;
  const auto show = [&]() {
    pbr::ShellFeedback::ShowConfirmWithCheckbox(
        state, "Title", "Message", "Remember", false, [&confirmed](bool ok, bool) { confirmed += ok ? 1 : 0; }, "Keep",
        "Quit",
        [&](bool remember) {
          ++alt;
          alt_remember = remember;
        });
  };
  show();
  EXPECT_EQ(std::string(state.dialog.alt_label.c_str()), "Quit");
  pbr::ShellFeedback::DialogCancel(state);
  EXPECT_FALSE(state.dialog.active);
  EXPECT_EQ(confirmed + alt, 0);

  show();
  state.dialog.checkbox_checked = true;
  pbr::ShellFeedback::DialogAlt(state);
  EXPECT_EQ(alt, 1);
  EXPECT_TRUE(alt_remember);
  EXPECT_EQ(confirmed, 0);
  EXPECT_FALSE(state.dialog.active);

  show();
  pbr::ShellFeedback::DialogOk(state);
  EXPECT_EQ(confirmed, 1);
  EXPECT_EQ(alt, 1);

  // A later dialog without a middle button carries none over.
  pbr::ShellFeedback::ShowConfirm(state, "Title", "Message", [](bool) {});
  EXPECT_TRUE(state.dialog.alt_label.empty());
  pbr::ShellFeedback::DialogAlt(state);
  EXPECT_TRUE(state.dialog.active) << "no middle button, nothing to press";
}

// iPad window / full screen: a bottom safe-area inset must not leave a black band under the wide layout.
TEST(ShellHostTest, ExpandedLayoutRunsToTheWindowBottom) {
  const pbr::ShellConfig config{};
  pbr::CompactChromeLayout layout = pbr::ShellLayout::ComputeCompactChromeLayout(config, 24, 20);
  EXPECT_FLOAT_EQ(layout.shell_bottom_dp, 20.f); // the phone-style result: the document would end above the inset
  pbr::ShellLayout::ExtendExpandedToWindowBottom(layout, 20);
  EXPECT_FLOAT_EQ(layout.shell_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(layout.content_bottom_inset_dp, 20.f); // #shell-root clears the inset instead
  EXPECT_FLOAT_EQ(layout.content_top_dp, 24.f);

  // Desktop (no inset): unchanged.
  pbr::CompactChromeLayout desktop = pbr::ShellLayout::ComputeCompactChromeLayout(config, 0, 0, 38.f);
  pbr::ShellLayout::ExtendExpandedToWindowBottom(desktop, 0);
  EXPECT_FLOAT_EQ(desktop.shell_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(desktop.content_bottom_inset_dp, 0.f);

  // Keyboard up: the keyboard inset already lifts #shell-root; it is not added twice.
  pbr::CompactChromeLayout keyboard = pbr::ShellLayout::ComputeCompactChromeLayout(config, 24, 336);
  pbr::ShellLayout::ExtendExpandedToWindowBottom(keyboard, 336);
  EXPECT_FLOAT_EQ(keyboard.shell_bottom_dp, 0.f);
  EXPECT_FLOAT_EQ(keyboard.content_bottom_inset_dp, 336.f);
}

TEST(ShellHostTest, ProjectShellChromeSnapshot) {
  using namespace pbr;

  ShellState state{};
  state.column_layout = ColumnLayout::Stacked;
  state.rail = false;
  state.nav_tab = NavTab::Me;

  PaneState detail_pane;
  detail_pane.spec.key = "settings_section";
  ShellLayout::Stack(state).PushPage(detail_pane);

  const ShellChromeSnapshot snap = ProjectShellChromeSnapshot(state);
  EXPECT_EQ(snap.column_layout, ColumnLayout::Stacked);
  EXPECT_EQ(snap.nav_tab, NavTab::Me);
  EXPECT_EQ(snap.top_page_key, "settings_section");
  EXPECT_EQ(snap.primary_pane_key, "") << "the phone has no detail column";

  state.column_layout = ColumnLayout::Split;
  state.rail = true;
  EXPECT_EQ(ProjectShellChromeSnapshot(state).primary_pane_key, "settings_section")
      << "the wide column shows the stack's top";
}

TEST(ShellHostTest, TheChromeSnapshotSaysWhetherALayerIsOverTheChat) {
  using namespace pbr;

  ShellState wide{};
  EXPECT_FALSE(ProjectShellChromeSnapshot(wide).layer_over_chat) << "the wide chat with nothing over it";

  ShellState dialog = wide;
  dialog.dialog.active = true;
  EXPECT_TRUE(ProjectShellChromeSnapshot(dialog).layer_over_chat);

  ShellState overlay = wide;
  overlay.overlay_stack.push_back({1, OverlayKind::Generic, "dialog", "views/dialog.rml", {}});
  EXPECT_TRUE(ProjectShellChromeSnapshot(overlay).layer_over_chat);

  ShellState transient = wide;
  PaneState pane;
  pane.spec.key = "settings";
  pane.id = 1;
  ShellLayout::Stack(transient).PushPage(pane);
  EXPECT_TRUE(ProjectShellChromeSnapshot(transient).layer_over_chat);

  ShellState pin = wide;
  pin.pin_gate.active = true;
  EXPECT_TRUE(ProjectShellChromeSnapshot(pin).layer_over_chat);

  ShellState ring = wide;
  ring.call_ring.active = true;
  EXPECT_TRUE(ProjectShellChromeSnapshot(ring).layer_over_chat);

  // The wide layout's call is its card and its chat's picture: the chat stays usable,
  // except while the picture fills the window.
  ShellState call = wide;
  call.call_in_progress.active = true;
  EXPECT_FALSE(ProjectShellChromeSnapshot(call).layer_over_chat) << "a desktop call's card covers nothing";
  call.call_picture = CallPicture::FillWindow;
  EXPECT_TRUE(ProjectShellChromeSnapshot(call).layer_over_chat) << "its picture filling the window";
  call.call_picture = CallPicture::TwoThirds;
  call.dialog.active = true;
  EXPECT_TRUE(ProjectShellChromeSnapshot(call).layer_over_chat) << "a dialog over it is over the chat";
  // The phone's call page covers the chat; shrunk to the chip it does not.
  ShellState phone_call = call;
  phone_call.dialog.active = false;
  phone_call.column_layout = ColumnLayout::Stacked;
  phone_call.rail = false;
  EXPECT_TRUE(ProjectShellChromeSnapshot(phone_call).layer_over_chat) << "a call's page";
  phone_call.call_in_progress.mode = CallChromeMode::Minimized;
  EXPECT_FALSE(ProjectShellChromeSnapshot(phone_call).layer_over_chat)
      << "a minimised call is a chip, the chat stays usable";
  phone_call.dialog.active = true;
  EXPECT_TRUE(ProjectShellChromeSnapshot(phone_call).layer_over_chat)
      << "a dialog over the chip is still over the chat";

  // The narrow window: the chat page itself is the top, and not "a layer over it".
  ShellState chat_page{};
  chat_page.column_layout = ColumnLayout::Stacked;
  chat_page.rail = false;
  ShellLayout::Stack(chat_page).OpenChat();
  EXPECT_FALSE(ProjectShellChromeSnapshot(chat_page).layer_over_chat);
  ShellState sheet = chat_page;
  sheet.auxiliary_open = true;
  EXPECT_TRUE(ProjectShellChromeSnapshot(sheet).layer_over_chat);
  ShellState under_me = chat_page; // the chat on the AI page's stack, Settings shown
  under_me.nav_tab = NavTab::Me;
  EXPECT_TRUE(ProjectShellChromeSnapshot(under_me).layer_over_chat) << "the chat waits on another tab";
}

TEST(ShellHostTest, AuxiliaryWidthClamp) {
  using namespace pbr;

  EXPECT_EQ(ShellLayout::ClampAuxiliaryWidthDp(0), 280);
  EXPECT_EQ(ShellLayout::ClampAuxiliaryWidthDp(279), 280);
  EXPECT_EQ(ShellLayout::ClampAuxiliaryWidthDp(280), 280);
  EXPECT_EQ(ShellLayout::ClampAuxiliaryWidthDp(320), 320);
  EXPECT_EQ(ShellLayout::ClampAuxiliaryWidthDp(640), 640);
  EXPECT_EQ(ShellLayout::ClampAuxiliaryWidthDp(641), 640);
  EXPECT_EQ(ShellLayout::ClampAuxiliaryWidthDp(100000), 640);
  EXPECT_EQ(ShellState{}.auxiliary_width_dp, ShellLayout::kAuxiliaryDefaultWidthDp);
}

TEST(ShellHostTest, SidebarWidthClampAndVisibility) {
  using namespace pbr;

  EXPECT_EQ(ShellLayout::ClampSidebarWidthDp(0), 280);
  EXPECT_EQ(ShellLayout::ClampSidebarWidthDp(240), 280) << "a width saved before the 280 floor is clamped up on load";
  EXPECT_EQ(ShellLayout::ClampSidebarWidthDp(279), 280);
  EXPECT_EQ(ShellLayout::ClampSidebarWidthDp(280), 280);
  EXPECT_EQ(ShellLayout::ClampSidebarWidthDp(320), 320);
  EXPECT_EQ(ShellLayout::ClampSidebarWidthDp(480), 480);
  EXPECT_EQ(ShellLayout::ClampSidebarWidthDp(481), 480);
  EXPECT_EQ(ShellLayout::ClampSidebarWidthDp(100000), 480);
  EXPECT_EQ(ShellState{}.sidebar_width_dp, ShellLayout::kSidebarDefaultWidthDp);
  EXPECT_FALSE(ShellState{}.sidebar_collapsed);

  ShellState state{};
  state.column_layout = ColumnLayout::Split;
  state.rail = true;
  state.nav_tab = NavTab::Sessions;
  EXPECT_TRUE(ShellLayout::SecondaryPaneShown(state));
  state.sidebar_collapsed = true;
  EXPECT_FALSE(ShellLayout::SecondaryPaneShown(state));
  state.sidebar_collapsed = false;
  state.nav_tab = NavTab::Home;
  EXPECT_TRUE(ShellLayout::SecondaryPaneShown(state)) << "AI has its conversation list beside it in the wide layout";
  EXPECT_STREQ(ShellLayout::ExpandedNavContentKey(NavTab::Home), "ai_list");
  EXPECT_EQ(ShellLayout::NavContentKey(NavTab::Home), nullptr) << "the phone's Home has no list column";
  state.nav_tab = NavTab::Me;
  EXPECT_TRUE(ShellLayout::SecondaryPaneShown(state));
  state.column_layout = ColumnLayout::Stacked;
  state.rail = false;
  EXPECT_FALSE(ShellLayout::SecondaryPaneShown(state));

  // Collapsed lists come back on tabs that have one (AI too, since its conversations are a list beside it).
  EXPECT_FALSE(ShellLayout::SidebarCollapsedAfterNavSelect(true, NavTab::Sessions));
  EXPECT_FALSE(ShellLayout::SidebarCollapsedAfterNavSelect(true, NavTab::Contacts));
  EXPECT_FALSE(ShellLayout::SidebarCollapsedAfterNavSelect(true, NavTab::Me));
  EXPECT_FALSE(ShellLayout::SidebarCollapsedAfterNavSelect(true, NavTab::Home));
  EXPECT_FALSE(ShellLayout::SidebarCollapsedAfterNavSelect(false, NavTab::Home));
}

TEST(ShellHostTest, AChatPickedOnThePhonesHomeOpensFromChats) {
  // Kenneth 2026-11-04 (PLAN-ui-refresh-impl 62.5): a tap on Home's "New messages" row only made it vanish.
  using namespace pbr;
  EXPECT_TRUE(ShellLayout::OpenChatSwitchesToChats(ColumnLayout::Stacked, NavTab::Home));
  EXPECT_FALSE(ShellLayout::OpenChatSwitchesToChats(ColumnLayout::Stacked, NavTab::Sessions));
  EXPECT_TRUE(ShellLayout::OpenChatSwitchesToChats(ColumnLayout::Stacked, NavTab::Me))
      << "Settings holds no chat (NV007)";
  EXPECT_FALSE(ShellLayout::OpenChatSwitchesToChats(ColumnLayout::Split, NavTab::Home))
      << "the desktop keeps its panes";
}

TEST(ShellHostTest, AnOverLongPasteInThePinBoxIsHiddenNotRendered) {
  // B166 (transfer code) then B167 (a transfer code pasted into the phrase box): rendering a multi-KB value in the
  // RmlUi textarea froze the app on device. Anything too big to render is hidden behind a confirmation instead.
  using namespace pbr;
  // Transfer-code box (!phrase_flow): any non-empty paste is a code; hide it. Empty stays visible.
  EXPECT_FALSE(ShellLayout::PinGatePayloadTooBigToRender(/*phrase_flow=*/false, 0));
  EXPECT_TRUE(ShellLayout::PinGatePayloadTooBigToRender(/*phrase_flow=*/false, 20));
  EXPECT_TRUE(ShellLayout::PinGatePayloadTooBigToRender(/*phrase_flow=*/false, 4096));
  // Phrase box: a typed or short-pasted 24-word phrase (hundreds of bytes) stays visible; a transfer code dropped in
  // by mistake (kilobytes) is hidden.
  EXPECT_FALSE(ShellLayout::PinGatePayloadTooBigToRender(/*phrase_flow=*/true, 0));
  EXPECT_FALSE(ShellLayout::PinGatePayloadTooBigToRender(/*phrase_flow=*/true, 216));
  EXPECT_FALSE(ShellLayout::PinGatePayloadTooBigToRender(/*phrase_flow=*/true, 512));
  EXPECT_TRUE(ShellLayout::PinGatePayloadTooBigToRender(/*phrase_flow=*/true, 4096));
}

namespace {

using namespace pbr;

// RequestSyncLayout queues a UI task that holds the host; the UI queue is not run here, so the hosts made here live
// until the process ends (a freed one would leave that task dangling), kept reachable so leak checkers stay quiet.
ShellHost& KeptHost() {
  static std::vector<std::unique_ptr<ShellHost>> hosts;
  return *hosts.emplace_back(std::make_unique<ShellHost>());
}

ShellHost& PhoneHost(const NavTab tab) {
  ShellHost& host = KeptHost();
  host.State().column_layout = ColumnLayout::Stacked;
  host.State().rail = false;
  ShellLayout::SyncColumnLayoutString(host.State());
  host.SelectNavTab(tab);
  return host;
}

// Opens a chat overlay as ChatController does for a chat picked on that tab.
void OpenChat(ShellHost& host) {
  host.RegisterPane({.key = "chat", .rml_path = "views/chat.rml", .provides_composer = true});
  host.OpenChatHere("chat-1");
}

} // namespace

// The stack bar's chevron (projects/nav-stacks NV001, NV003) shows while the shown stack has an entry over its first
// page: a chat, a pushed page, a settings section; never on a tab's first page, nor on the desktop.
TEST(ShellHostPhoneTabsTest, TheStackBarsChevronFollowsTheShownStack) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  EXPECT_FALSE(host.State().stack_back_shown) << "Chats' first page";
  OpenChat(host);
  EXPECT_TRUE(host.State().stack_back_shown) << "a chat";
  // The chat's working-set sheet is above the bar, its scrim dimming it (components.rcss): the bar stays as it is, and a
  // page pushed closes the sheet, which would cover it.
  host.SetAuxiliaryAvailable(true);
  host.OpenAuxiliary();
  ASSERT_TRUE(host.State().auxiliary_open);
  EXPECT_TRUE(host.State().stack_back_shown);
  host.PushTransient({.key = "contact_detail"});
  EXPECT_FALSE(host.State().auxiliary_open) << "a page pushed closes the sheet";
  EXPECT_TRUE(host.State().stack_back_shown) << "a page over the chat";
  host.SelectNavTab(NavTab::Me);
  EXPECT_FALSE(host.State().stack_back_shown) << "Settings' first page";
  host.PushLocalBack("settings_detail", []() {});
  EXPECT_TRUE(host.State().stack_back_shown) << "a settings section";
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_FALSE(host.State().stack_back_shown) << "back on Settings' first page";
  host.SelectNavTab(NavTab::Sessions);
  EXPECT_TRUE(host.State().stack_back_shown) << "Chats kept its chat and page";
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_FALSE(host.State().stack_back_shown) << "back on Chats' first page";

  ShellHost& desktop = KeptHost();
  desktop.PushTransient({.key = "contact_detail"});
  EXPECT_FALSE(desktop.State().stack_back_shown) << "the desktop's pages keep their own back";
}

// The view whose items the stack bar shows (projects/nav-stacks § 3): the top entry's, or the tab's first page's.
TEST(ShellHostPhoneTabsTest, TheStackBarShowsTheTopEntrysViewOrTheFirstPages) {
  ShellState state;
  state.column_layout = ColumnLayout::Stacked;
  state.rail = false;
  state.nav_tab = NavTab::Home;
  EXPECT_EQ(ShellLayout::StackBarView(state, nullptr), "home");
  state.nav_tab = NavTab::Sessions;
  EXPECT_EQ(ShellLayout::StackBarView(state, nullptr), "sidebar");
  state.nav_tab = NavTab::Me;
  EXPECT_EQ(ShellLayout::StackBarView(state, nullptr), "settings");
  NavEntry chat{.kind = NavEntryKind::Chat, .thread_id = "t1"};
  EXPECT_EQ(ShellLayout::StackBarView(state, &chat), "chat");
  NavEntry page{.kind = NavEntryKind::Page};
  page.page.spec.key = "contacts";
  EXPECT_EQ(ShellLayout::StackBarView(state, &page), "contacts");
  NavEntry section{.kind = NavEntryKind::Section, .section = "settings_subpage"};
  EXPECT_EQ(ShellLayout::StackBarView(state, &section), "settings_subpage");
}

// The stack bar's titles (projects/nav-stacks NV004): the top entry's and the one under it, asked of the owners each
// time the bar syncs, so a changed name shows without telling the shell. A chat has none (its centre is its own); a tab's
// first page has its large title's, which the bar shows once that has scrolled away (the --first class), and which
// shows under the first entry only then.
TEST(ShellHostPhoneTabsTest, TheStackBarsTitlesAreTheTopEntrysAndTheOneUnderIt) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  std::string person = "Ann";
  host.SetEntryTitles([&person](const NavEntry& entry) -> std::string {
    if (entry.kind == NavEntryKind::Section) {
      return "Section " + entry.section;
    }
    if (entry.kind != NavEntryKind::Page) {
      return {};
    }
    return entry.page.spec.key == "contact_detail" ? person : "Groups";
  });
  EXPECT_FALSE(ShellHost::FirstPageTitle(NavTab::Sessions).empty());
  EXPECT_EQ(host.State().stack_title, ShellHost::FirstPageTitle(NavTab::Sessions)) << "Chats' first page";
  EXPECT_TRUE(host.State().stack_first_page);
  OpenChat(host);
  EXPECT_FALSE(host.State().stack_first_page);
  EXPECT_EQ(host.State().stack_title, "") << "the chat's centre is its own";
  host.PushTransient({.key = "group_list"});
  EXPECT_EQ(host.State().stack_title, "Groups");
  EXPECT_EQ(host.State().stack_title_under, "") << "the chat under it";
  host.PushTransient({.key = "contact_detail"});
  EXPECT_EQ(host.State().stack_title, "Ann");
  EXPECT_EQ(host.State().stack_title_under, "Groups");
  person = "Ann Lee"; // renamed on the page
  host.SyncStackBar();
  EXPECT_EQ(host.State().stack_title, "Ann Lee");
  host.PopTransient();
  EXPECT_EQ(host.State().stack_title, "Groups");

  host.SelectNavTab(NavTab::Me);
  EXPECT_FALSE(ShellHost::FirstPageTitle(NavTab::Me).empty());
  EXPECT_EQ(host.State().stack_title, ShellHost::FirstPageTitle(NavTab::Me)) << "Settings' first page";
  EXPECT_TRUE(host.State().stack_first_page);
  host.PushLocalBack("settings_detail", []() {});
  EXPECT_EQ(host.State().stack_title, "Section settings_detail");
  EXPECT_EQ(host.State().stack_title_under, "") << "the large title shows under it: the bar has none to fade in";
  host.SetLargeTitleCollapsed(true);
  EXPECT_EQ(host.State().stack_title_under, ShellHost::FirstPageTitle(NavTab::Me)) << "scrolled away: the bar's";
  host.PushLocalBack("settings_subpage", []() {});
  EXPECT_EQ(host.State().stack_title, "Section settings_subpage");
  EXPECT_EQ(host.State().stack_title_under, "Section settings_detail");
  host.SetLargeTitleCollapsed(false);

  host.SelectNavTab(NavTab::Home);
  EXPECT_EQ(host.State().stack_title, "") << "Home has no title (NV009)";
  host.SetEntryTitles(nullptr); // the host is kept across tests
}

// Settings is a top-level tab (Hongwei 2026-12-17): its first page has no back, like AI's and Chats'; the system back
// is the platform's there.
TEST(ShellHostPhoneTabsTest, TheSystemBackOnSettingsHomeIsThePlatforms) {
  for (const NavTab from : {NavTab::Sessions, NavTab::Home}) {
    ShellHost& host = PhoneHost(from);
    host.SelectNavTab(NavTab::Me);
    EXPECT_EQ(host.State().nav_tab_str, "me") << "the bar highlights Settings itself";
    EXPECT_TRUE(host.SettingsHomeRootShown()) << "a root page: no back arrow";
    EXPECT_EQ(ShellLayout::CompactTabBarDp(host.State()), ShellConfig{}.compact_nav_height_dp)
        << "Settings keeps the tab bar";
    EXPECT_EQ(host.BackTarget(), DismissTarget::None);
    EXPECT_FALSE(host.HandleDismiss());
    EXPECT_EQ(host.State().nav_tab, NavTab::Me) << "the platform's (minimise), not another tab";
  }
}

// The bottom "Settings" segment: select_nav_tab('me') shows Settings, selected, with no back arrow.
TEST(ShellHostPhoneTabsTest, TheBottomSettingsSegmentOpensSettingsAsARootPage) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  host.OnNavTabClicked("me");
  EXPECT_EQ(host.State().nav_tab, NavTab::Me);
  EXPECT_EQ(host.State().nav_tab_str, "me");
  EXPECT_TRUE(host.SettingsHomeRootShown());
  EXPECT_EQ(ShellLayout::CompactTabBarDp(host.State()), ShellConfig{}.compact_nav_height_dp);
  // AI drawer's "me" row and the chat hints' deep link select Settings the same way.
  ShellHost& drawer = PhoneHost(NavTab::Home);
  drawer.SelectNavTab(NavTab::Me);
  EXPECT_EQ(drawer.State().nav_tab_str, "me");
  // From Settings, Chats and AI land on the tapped page.
  host.OnNavTabClicked("sessions");
  EXPECT_EQ(host.State().nav_tab, NavTab::Sessions);
  EXPECT_EQ(host.State().nav_tab_str, "sessions");
  host.OnNavTabClicked("me");
  host.OnNavTabClicked("home");
  EXPECT_EQ(host.State().nav_tab, NavTab::Home);
  EXPECT_EQ(host.State().nav_tab_str, "home");
}

// A secret page hides the bar; closing it brings the bar back with "Settings" still selected.
TEST(ShellHostPhoneTabsTest, TheSecretPageHidesTheBottomSwitchAndSettingsStaysSelected) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  host.OnNavTabClicked("me");
  host.SetSecretPageOpen(true);
  EXPECT_EQ(ShellLayout::CompactTabBarDp(host.State()), 0.f);
  host.SetSecretPageOpen(false);
  EXPECT_EQ(ShellLayout::CompactTabBarDp(host.State()), ShellConfig{}.compact_nav_height_dp);
  EXPECT_EQ(host.State().nav_tab_str, "me");
}

// Settings opened from a chat (a hint in that chat): Settings is a plain tab with no back (projects/nav-stacks NV007);
// the chat stays on the Chats stack, and the bottom "Chats" finds it.
TEST(ShellHostPhoneTabsTest, SettingsFromAChatLeavesTheChatOnChats) {
  const auto open_settings_from_thread = []() -> ShellHost& {
    ShellHost& host = PhoneHost(NavTab::Sessions);
    OpenChat(host);
    MakeShellNavigationPorts(host).select_nav_tab(NavTab::Me);
    return host;
  };
  ShellHost& host = open_settings_from_thread();
  EXPECT_EQ(host.State().nav_tab_str, "me");
  EXPECT_TRUE(host.SettingsHomeRootShown()) << "no back arrow";
  EXPECT_FALSE(ShellLayout::ChatOpen(host.State()));
  EXPECT_TRUE(ShellLayout::StackOf(host.State(), NavTab::Sessions).HasChat());

  ShellHost& by_chats_segment = open_settings_from_thread();
  by_chats_segment.OnNavTabClicked("sessions");
  EXPECT_TRUE(ShellLayout::ChatOpen(by_chats_segment.State()));

  ShellHost& by_ai_segment = open_settings_from_thread();
  by_ai_segment.OnNavTabClicked("home");
  EXPECT_EQ(by_ai_segment.State().nav_tab, NavTab::Home);
  EXPECT_FALSE(ShellLayout::ChatOpen(by_ai_segment.State())) << "AI leaves for the AI page";
  EXPECT_TRUE(ShellLayout::StackOf(by_ai_segment.State(), NavTab::Sessions).HasChat())
      << "Chats keeps its thread for the way back (projects/nav-stacks NV002)";

  // A chat opened while Settings shows goes on Chats, never on Settings' stack.
  ShellHost& opened_on_me = PhoneHost(NavTab::Me);
  opened_on_me.OpenChatHere("chat-2");
  EXPECT_EQ(opened_on_me.State().nav_tab, NavTab::Sessions);
  EXPECT_EQ(ShellLayout::Stack(opened_on_me.State()).ChatThread(), "chat-2");
  EXPECT_TRUE(ShellLayout::StackOf(opened_on_me.State(), NavTab::Me).Empty());
}

// A second tap on the selected "Settings" goes back to the Settings home from a sub-page.
TEST(ShellHostPhoneTabsTest, TappingSettingsAgainFromASubPageReturnsToTheSettingsHome) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  host.OnNavTabClicked("me");
  int closed = 0;
  host.PushLocalBack("settings_detail", [&closed]() { ++closed; });
  host.PushLocalBack("settings_subpage", [&closed]() { ++closed; });
  host.PushTransient({.key = "contact_detail"});
  ASSERT_TRUE(host.HasLocalBack("settings_subpage"));
  host.OnNavTabClicked("me");
  EXPECT_EQ(closed, 2) << "both levels were closed through their own commit";
  EXPECT_FALSE(host.HasLocalBack("settings_detail"));
  EXPECT_FALSE(host.HasLocalBack("settings_subpage"));
  EXPECT_FALSE(ShellLayout::Stack(host.State()).HasPages());
  EXPECT_EQ(host.State().nav_tab, NavTab::Me);
  EXPECT_EQ(host.State().nav_tab_str, "me");
}

// One stack per tab, and back takes its top off whatever it is (projects/nav-stacks nv1): a page pushed over a
// settings section closes before the section, a layer over a section before the section, a section opened inside a
// pushed page before the page.
TEST(ShellHostPhoneTabsTest, BackClosesTheTopOfTheStackWhateverItIs) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  host.OnNavTabClicked("me");
  int detail = 0;
  host.PushLocalBack("settings_detail", [&detail]() { ++detail; });
  host.PushTransient({.key = "blocked_people"});
  EXPECT_EQ(host.BackTarget(), DismissTarget::Transient);
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_FALSE(ShellLayout::Stack(host.State()).HasPages());
  EXPECT_EQ(detail, 0) << "the section under the page stays";

  host.PushLayer({.key = "avatar_view", .full_screen = true});
  EXPECT_EQ(host.BackTarget(), DismissTarget::OverlayLayer);
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_TRUE(host.State().overlay_stack.empty());
  EXPECT_EQ(detail, 0) << "the layer went, not the section under it";
  EXPECT_EQ(host.BackTarget(), DismissTarget::LocalBack);
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_EQ(detail, 1);

  // A sheet with its own bar (a picker with steps) keeps that to the layer the shell draws, which then has no X.
  host.PushLayer({.key = "people_picker", .page_sheet = true, .own_bar = true});
  ASSERT_EQ(host.State().overlay_stack.size(), 1u);
  EXPECT_TRUE(host.State().overlay_stack.back().own_bar);
  EXPECT_TRUE(host.HandleDismiss()) << "the system back still closes it";
  EXPECT_TRUE(host.State().overlay_stack.empty());

  int subpage = 0;
  host.PushTransient({.key = "settings_detail"});
  host.PushLocalBack("settings_subpage", [&subpage]() { ++subpage; });
  EXPECT_EQ(host.BackTarget(), DismissTarget::LocalBack);
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_EQ(subpage, 1);
  EXPECT_TRUE(ShellLayout::Stack(host.State()).HasPages()) << "the page the section was in stays";
  EXPECT_EQ(host.BackTarget(), DismissTarget::Transient);
}

// One back resolver for the swipe, the system back and the arrow: for each kind of settings page it names the right
// thing to close (a level at a time, ending on the Settings home).
TEST(ShellHostPhoneTabsTest, TheBackResolverNamesTheRightTargetOnEverySettingsPage) {
  // Home: a tab's first page, nothing to close.
  ShellHost& home = PhoneHost(NavTab::Sessions);
  home.OnNavTabClicked("me");
  EXPECT_EQ(home.BackTarget(), DismissTarget::None);
  // A sub-page on the local back stack: closes that page first.
  ShellHost& local = PhoneHost(NavTab::Sessions);
  local.OnNavTabClicked("me");
  local.PushLocalBack("settings_detail", []() {});
  EXPECT_EQ(local.BackTarget(), DismissTarget::LocalBack);
  // A pushed page (a contact's page, blocked people) over Settings: the pushed page first.
  ShellHost& pushed = PhoneHost(NavTab::Sessions);
  pushed.OnNavTabClicked("me");
  pushed.PushTransient({.key = "blocked_people"});
  EXPECT_EQ(pushed.BackTarget(), DismissTarget::Transient);
  // Two levels deep (a choice page over a section): level by level, ending on the Settings home.
  ShellHost& deep = PhoneHost(NavTab::Sessions);
  deep.OnNavTabClicked("me");
  int closed = 0;
  deep.PushLocalBack("settings_detail", [&closed]() { ++closed; });
  deep.PushLocalBack("settings_subpage", [&closed]() { ++closed; });
  EXPECT_EQ(deep.BackTarget(), DismissTarget::LocalBack);
  EXPECT_TRUE(deep.HandleDismiss());
  EXPECT_TRUE(deep.HandleDismiss());
  EXPECT_EQ(closed, 2);
  EXPECT_EQ(deep.State().nav_tab, NavTab::Me);
  EXPECT_EQ(deep.BackTarget(), DismissTarget::None);
  EXPECT_FALSE(deep.HandleDismiss()) << "the Settings home is a root page: the platform's";
  EXPECT_EQ(deep.State().nav_tab, NavTab::Me);
}

// The desktop is untouched: Me is a plain tab there, no back, no bar.
TEST(ShellHostPhoneTabsTest, TheDesktopIsUnchangedByTheSettingsSegment) {
  ShellHost& desktop = KeptHost();
  desktop.SelectNavTab(NavTab::Me);
  EXPECT_EQ(desktop.State().nav_tab, NavTab::Me);
  EXPECT_FALSE(desktop.HandleDismiss());
  EXPECT_EQ(desktop.State().nav_tab, NavTab::Me);
  EXPECT_FALSE(desktop.SettingsHomeRootShown());
  EXPECT_EQ(desktop.BackTarget(), DismissTarget::None);
}

// The wide layout's AI tab: with a conversation open beside its list, picking AI again goes back to the AI home (the
// tab is reported as activated, which resets the page); in the phone layout a second tap is the drawer's, untouched.
TEST(ShellHostPhoneTabsTest, ASecondPickOfAiOnTheWideLayoutLeavesTheConversationForTheAiHome) {
  ShellHost& wide = KeptHost();
  wide.State().column_layout = ColumnLayout::Split;
  wide.State().rail = true;
  ShellLayout::SyncColumnLayoutString(wide.State());
  wide.SelectNavTab(NavTab::Home);
  wide.RegisterPane({.key = "chat", .rml_path = "views/chat.rml", .provides_composer = true});
  std::vector<NavTab> activated;
  wide.SetOnNavTabChanged([&activated](const NavTab tab) { activated.push_back(tab); });
  wide.SelectNavTab(NavTab::Home); // nothing open: not a new activation
  EXPECT_TRUE(activated.empty());
  wide.OpenChatHere("ai-1");
  wide.SelectNavTab(NavTab::Home);
  EXPECT_EQ(activated, std::vector<NavTab>{NavTab::Home}) << "the AI home is activated again";
  EXPECT_EQ(ShellLayout::ColumnKey(wide.State()), "home");
  EXPECT_TRUE(ShellLayout::Stack(wide.State()).Empty());
  wide.SelectNavTab(NavTab::Home);
  EXPECT_EQ(activated.size(), 1u) << "already on the AI home";

  ShellHost& phone = PhoneHost(NavTab::Home);
  std::vector<NavTab> phone_activated;
  phone.SetOnNavTabChanged([&phone_activated](const NavTab tab) { phone_activated.push_back(tab); });
  phone.RegisterPane({.key = "chat", .rml_path = "views/chat.rml", .provides_composer = true});
  phone.OpenChatHere("ai-1");
  phone.SelectNavTab(NavTab::Home);
  EXPECT_TRUE(phone_activated.empty());
  EXPECT_TRUE(ShellLayout::ChatOpen(phone.State())) << "the phone keeps it";
}

// Reset my profile on the wide layout (Settings with a section open in the right pane, a page sheet over it): the shell
// goes to the AI tab with nothing of the old account beside the list, nothing pushed and no layer over the first-run page.
TEST(ShellHostPhoneTabsTest, AProfileResetOnTheWideLayoutLeavesNoPaneOrLayerOfTheOldAccount) {
  ShellHost& wide = KeptHost();
  wide.State().column_layout = ColumnLayout::Split;
  wide.State().rail = true;
  ShellLayout::SyncColumnLayoutString(wide.State());
  wide.SelectNavTab(NavTab::Me);
  wide.RegisterPane({.key = "settings_detail", .rml_path = "views/settings_detail.rml"});
  wide.PushLocalBack("settings_detail", []() {});
  wide.PushLayer({.key = "avatar_view", .full_screen = true});
  ASSERT_EQ(wide.State().nav_tab, NavTab::Me);
  ASSERT_FALSE(wide.State().overlay_stack.empty());

  wide.SelectNavTab(NavTab::Home);
  wide.ClearTabContext();
  wide.CloseAllLayers();

  EXPECT_EQ(wide.State().nav_tab, NavTab::Home);
  EXPECT_STREQ(ShellLayout::ExpandedNavContentKey(wide.State().nav_tab), "ai_list")
      << "the list column is the AI list again";
  EXPECT_EQ(ShellLayout::ColumnKey(wide.State()), "home") << "the right pane is the AI home";
  EXPECT_FALSE(wide.HasLocalBack("settings_detail")) << "Settings' section is gone with the account";
  EXPECT_FALSE(wide.State().auxiliary_open);
  EXPECT_FALSE(ShellLayout::Stack(wide.State()).HasPages());
  EXPECT_TRUE(wide.State().overlay_stack.empty());
}

// A page pushed in the wide settings pane (Security > PIN, the recovery phrase) goes up one level on Escape and on the
// system back, through its own commit, and leaves the section (and the pane) as they are.
TEST(ShellHostPhoneTabsTest, EscapeOnTheWideLayoutClosesAPushedSettingsPageAndNothingElse) {
  ShellHost& wide = KeptHost();
  wide.State().column_layout = ColumnLayout::Split;
  wide.State().rail = true;
  ShellLayout::SyncColumnLayoutString(wide.State());
  wide.SelectNavTab(NavTab::Me);
  wide.RegisterPane({.key = "settings_detail", .rml_path = "views/settings_detail.rml"});
  wide.PushLocalBack("settings_detail", []() {});
  int closed = 0;
  wide.PushLocalBack("settings_subpage", [&closed]() { ++closed; });
  ASSERT_TRUE(wide.HasLocalBack("settings_subpage"));
  EXPECT_TRUE(wide.HandleDismiss());
  EXPECT_EQ(closed, 1);
  EXPECT_FALSE(wide.HasLocalBack("settings_subpage"));
  EXPECT_EQ(wide.State().nav_tab, NavTab::Me);
  EXPECT_EQ(ShellLayout::ColumnKey(wide.State()), "settings_detail") << "the section stays in the pane";
}

// The desktop title strip: "PP" plain, "PP · name" with a nickname, plain again after a reset; the strip binds the text.
TEST(ShellHostPhoneTabsTest, TheTitleStripReadsPpDotNicknameOnceThereIsAName) {
  EXPECT_EQ(WindowTitleFor("PP", ""), "PP");
  EXPECT_EQ(WindowTitleFor("PP", "  \t"), "PP") << "a blank name is no name";
  EXPECT_EQ(WindowTitleFor("PP", "Ada"), "PP \xC2\xB7 Ada");
  EXPECT_EQ(WindowTitleFor("PP", " Ada Lovelace "), "PP \xC2\xB7 Ada Lovelace");

  ShellHost& host = KeptHost();
  host.SetWindowTitle(WindowTitleFor("PP", "Ada"));
  EXPECT_EQ(std::string(host.State().window_title.c_str()), "PP \xC2\xB7 Ada");
  host.SetWindowTitle(WindowTitleFor("PP", "Grace")); // the nickname changed
  EXPECT_EQ(std::string(host.State().window_title.c_str()), "PP \xC2\xB7 Grace");
  host.SetWindowTitle(WindowTitleFor("PP", "")); // after a reset
  EXPECT_EQ(std::string(host.State().window_title.c_str()), "PP");

  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / "samples/window_shell.rml");
  std::stringstream rml;
  rml << in.rdbuf();
  EXPECT_NE(rml.str().find("<p class=\"shell-titlebar-title\">{{window_title}}</p>"), std::string::npos)
      << "the strip shows the bound text";
}

// A tab switch closes the pushed pages one by one, each reported to its owner (ContactsController's open flags follow).
TEST(ShellHostPhoneTabsTest, ATabSwitchKeepsEachTabsPagesAndShowsThemAgain) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  std::vector<std::string> popped;
  std::vector<std::pair<std::string, int>> shown;
  host.SetOnTransientPopped([&popped](const std::string& key, int) { popped.push_back(key); });
  host.SetOnPageShown([&shown](const std::string& key, const int page_id) { shown.emplace_back(key, page_id); });
  const int on_chats = host.PushTransient({.key = "contact_detail"});
  host.SelectNavTab(NavTab::Home);
  EXPECT_TRUE(popped.empty()) << "nothing is popped (projects/nav-stacks NV002)";
  EXPECT_FALSE(ShellLayout::Stack(host.State()).HasPages()) << "the AI page shows";
  const int on_ai = host.PushTransient({.key = "contact_detail"});
  EXPECT_TRUE(shown.empty()) << "a push is not announced";

  host.SelectNavTab(NavTab::Sessions);
  EXPECT_EQ(ShellLayout::Stack(host.State()).TopPage()->id, on_chats);
  EXPECT_EQ(shown, (std::vector<std::pair<std::string, int>>{{"contact_detail", on_chats}}))
      << "the contact page's owner shows Chats' person again";
  shown.clear();
  host.SelectNavTab(NavTab::Home);
  EXPECT_EQ(shown, (std::vector<std::pair<std::string, int>>{{"contact_detail", on_ai}}));
  EXPECT_TRUE(popped.empty());
  host.SetOnTransientPopped(nullptr);
  host.SetOnPageShown(nullptr);
}

// The wide layout keeps each tab's stack too (adaptive-layout AL002): nothing pushed is closed by a tab switch.
TEST(ShellHostPhoneTabsTest, ATabSwitchOnTheWideLayoutKeepsEveryPushedPage) {
  ShellHost& host = KeptHost();
  host.SelectNavTab(NavTab::Sessions);
  std::vector<std::string> popped;
  host.SetOnTransientPopped([&popped](const std::string& key, int) { popped.push_back(key); });
  const int new_chat = host.PushTransient({.key = "new_chat"});
  host.PushTransient({.key = "add_contact"});
  host.SelectNavTab(NavTab::Home);
  EXPECT_TRUE(host.HasTransient(new_chat));
  EXPECT_FALSE(host.TransientOnShownStack(new_chat));
  EXPECT_TRUE(popped.empty());
  host.SelectNavTab(NavTab::Sessions);
  EXPECT_EQ(ShellLayout::ColumnKey(host.State()), "add_contact") << "shown again in the column";
  host.SetOnTransientPopped(nullptr);
}

TEST(ShellHostPhoneTabsTest, ATabAboutToOpenAChatShowsAtItsFirstPage) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  OpenChat(host);
  host.PushTransient({.key = "group_info"});
  std::vector<std::string> popped;
  std::vector<std::string> told_again;
  host.SetOnTransientPopped([&popped](const std::string& key, int) { popped.push_back(key); });
  host.SetOnCompactChatShownAgain([&told_again](const std::string& thread) { told_again.push_back(thread); });
  host.SelectNavTab(NavTab::Home);

  // A Home row opens another chat on Chats (ChatController::OnSelectThread): the old one is not shown first.
  MakeShellNavigationPorts(host).select_nav_tab_to_open(NavTab::Sessions);
  EXPECT_EQ(host.State().nav_tab, NavTab::Sessions);
  EXPECT_TRUE(ShellLayout::Stack(host.State()).Empty()) << "the list, the opening chat goes over it";
  EXPECT_EQ(popped, (std::vector<std::string>{"group_info"}));
  EXPECT_TRUE(told_again.empty()) << "chat-1 never comes back into the chat model";

  // On the shown tab (Message on a contact page over the chat): the pages go, the chat stays for the new thread.
  host.OpenChatHere("chat-1");
  host.PushTransient({.key = "contact_detail"});
  popped.clear();
  MakeShellNavigationPorts(host).select_nav_tab_to_open(NavTab::Sessions);
  EXPECT_EQ(popped, (std::vector<std::string>{"contact_detail"}));
  EXPECT_TRUE(ShellLayout::ChatOpen(host.State()));
  EXPECT_FALSE(ShellLayout::Stack(host.State()).HasPages());
  host.SetOnTransientPopped(nullptr);
  host.SetOnCompactChatShownAgain(nullptr);
}

TEST(ShellHostPhoneTabsTest, AHintOpensMeAtTheSettingsHome) {
  ShellHost& host = PhoneHost(NavTab::Me);
  std::vector<std::string> backs;
  host.PushLocalBack("settings_detail", [&backs]() { backs.emplace_back("detail"); });
  host.PushLocalBack("settings_subpage", [&backs]() { backs.emplace_back("subpage"); });
  host.SelectNavTab(NavTab::Sessions);
  EXPECT_TRUE(host.HasLocalBack("settings_subpage")) << "Me keeps its sections while Chats shows";
  MakeShellNavigationPorts(host).select_nav_tab_to_open(NavTab::Me); // SettingsController::OpenSection
  EXPECT_EQ(host.State().nav_tab, NavTab::Me);
  EXPECT_EQ(backs, (std::vector<std::string>{"subpage", "detail"})) << "each section's view put back, top first";
  EXPECT_FALSE(host.HasLocalBack("settings_detail"));
}

// One view, one model (projects/nav-stacks NV005): when a pop brings another page of a view up to the top-most of that
// view, its owner is told to show it again; a page just pushed is not announced (its owner filled the model), and a
// page that stays the top-most of its view is not announced again.
TEST(ShellHostPhoneTabsTest, APopNamesThePageAViewShowsAgain) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  std::vector<std::pair<std::string, int>> shown;
  host.SetOnPageShown([&shown](const std::string& key, const int page_id) { shown.emplace_back(key, page_id); });
  const int person = host.PushTransient({.key = "contact_detail"});
  const int group = host.PushTransient({.key = "group_info"});
  const int member = host.PushTransient({.key = "contact_detail"});
  const int other = host.PushTransient({.key = "contact_detail"});
  EXPECT_TRUE(shown.empty()) << "pushes are not announced";
  host.PopTransient();
  EXPECT_EQ(shown, (std::vector<std::pair<std::string, int>>{{"contact_detail", member}}));
  shown.clear();
  host.CloseTransient(member); // the member's page: the person's page under the group's is the top-most again
  EXPECT_EQ(shown, (std::vector<std::pair<std::string, int>>{{"contact_detail", person}})) << "once, after the pops";
  shown.clear();
  host.PopTransient(); // the group's info: the person's page was already named
  EXPECT_TRUE(shown.empty());
  EXPECT_FALSE(host.HasTransient(group));
  EXPECT_FALSE(host.HasTransient(other));
  EXPECT_TRUE(host.HasTransient(person));
  host.SetOnPageShown(nullptr);
}

// A tab in the bar on Settings (or a page pushed from it) shows that tab; Settings keeps its stack for the way back.
TEST(ShellHostPhoneTabsTest, ATabTapOnSettingsKeepsItsStackForTheWayBack) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  host.SelectNavTab(NavTab::Me);
  EXPECT_EQ(host.State().nav_tab_str, "me") << "the bar highlights Settings";
  host.PushTransient({.key = "contact_detail"});
  host.PushTransient({.key = "blocked_people"});
  ASSERT_EQ(ShellLayout::Stack(host.State()).PageCount(), 2u);
  EXPECT_EQ(ShellLayout::CompactTabBarDp(host.State()), 0.f) << "the bar is on Settings' first page only";

  host.OnNavTabClicked("home");
  EXPECT_EQ(host.State().nav_tab, NavTab::Home);
  EXPECT_FALSE(ShellLayout::Stack(host.State()).HasPages());
  EXPECT_EQ(host.State().nav_tab_str, "home");
  host.OnNavTabClicked("me");
  EXPECT_EQ(ShellLayout::Stack(host.State()).PageCount(), 2u) << "the blocked list over the contact, as left";

  // A second tap on Settings goes back to its home, from any page or section.
  host.PushLocalBack("settings_detail", []() {});
  host.OnNavTabClicked("me");
  EXPECT_TRUE(ShellLayout::Stack(host.State()).Empty());

  // From the AI page: back to the AI page, by the same tap.
  ShellHost& from_ai = PhoneHost(NavTab::Home);
  from_ai.SelectNavTab(NavTab::Me);
  EXPECT_EQ(from_ai.State().nav_tab_str, "me");
  from_ai.OnNavTabClicked("home");
  EXPECT_EQ(from_ai.State().nav_tab, NavTab::Home);

  // A secret page hides the bar on Settings only: it stays with Settings' stack (Settings closes the words itself).
  ShellHost& secret = PhoneHost(NavTab::Home);
  secret.SelectNavTab(NavTab::Me);
  secret.SetSecretPageOpen(true);
  EXPECT_EQ(ShellLayout::CompactTabBarDp(secret.State()), 0.f);
  secret.SelectNavTab(NavTab::Home);
  EXPECT_EQ(ShellLayout::CompactTabBarDp(secret.State()), ShellConfig{}.compact_nav_height_dp);
}

// Phones have no Contacts tab (projects/nav-stacks NV006): ContactsController::ShowContacts pushes its page.
TEST(ShellHostPhoneTabsTest, PhonesHaveNoContactsTab) {
  ShellHost& host = PhoneHost(NavTab::Home);
  host.SelectNavTab(NavTab::Contacts);
  EXPECT_EQ(host.State().nav_tab, NavTab::Home) << "nothing happens";
  ShellHost& wide = KeptHost();
  wide.SelectNavTab(NavTab::Contacts);
  EXPECT_EQ(wide.State().nav_tab, NavTab::Contacts) << "the wide layout keeps the tab";
}

TEST(ShellHostPhoneTabsTest, ContactsIsPushedOverAnOpenChatAndItsBackShowsTheChat) {
  ShellHost& host = PhoneHost(NavTab::Home);
  OpenChat(host);

  // ContactsController::ShowContacts (an invite) pushes the list on the shown stack.
  const ShellNavigationPorts ports = MakeShellNavigationPorts(host);
  const int contacts = ports.push_transient({.key = "contacts"});
  EXPECT_EQ(host.State().nav_tab, NavTab::Home);
  EXPECT_EQ(ports.snapshot().top_page_key, "contacts");
  EXPECT_TRUE(ShellLayout::Stack(host.State()).HasChat()) << "the chat stays under the page";
  const std::string rml = ShellLayoutRml(host.State(), false, "").ShellRoot();
  EXPECT_NE(rml.find("id=\"pane-contacts\""), std::string::npos);
  EXPECT_EQ(rml.find("shell-transient-chrome"), std::string::npos) << "its bar is the stack bar";
  EXPECT_EQ(rml.find("id=\"shell-bottom-chrome\""), std::string::npos) << "no tab bar over a chat's stack";

  EXPECT_EQ(host.BackTarget(), DismissTarget::Transient);
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_FALSE(host.HasTransient(contacts));
  EXPECT_TRUE(ShellLayout::ChatOpen(host.State())) << "the same chat";

  // Another tab in the bar shows its own stack; Home keeps the chat for the way back (projects/nav-stacks NV002).
  host.SelectNavTab(NavTab::Sessions);
  EXPECT_FALSE(ShellLayout::ChatOpen(host.State()));
  EXPECT_TRUE(ShellLayout::StackOf(host.State(), NavTab::Home).HasChat());
  host.SelectNavTab(NavTab::Home);
  EXPECT_TRUE(ShellLayout::ChatOpen(host.State()));
}

TEST(ShellHostPhoneTabsTest, SystemBackOnSettingsClosesItsSectionThenIsThePlatforms) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  host.SelectNavTab(NavTab::Me);
  // A settings page open: back closes it first, and Settings stays.
  bool page_closed = false;
  host.PushLocalBack("settings_detail", [&page_closed]() { page_closed = true; });
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_TRUE(page_closed);
  EXPECT_EQ(host.State().nav_tab, NavTab::Me);
  // Its first page, a tab in the bar with nothing open: back is the platform's (minimise), not the shell's.
  EXPECT_FALSE(host.HandleDismiss());
  EXPECT_EQ(host.State().nav_tab, NavTab::Me);

  // On the desktop Me is a plain tab: Escape there does not switch tabs.
  ShellHost& desktop = KeptHost();
  desktop.SelectNavTab(NavTab::Me);
  EXPECT_FALSE(desktop.HandleDismiss());
  EXPECT_EQ(desktop.State().nav_tab, NavTab::Me);
}

TEST(ShellHostPhoneTabsTest, SettingsEnteredOnTheDesktopIsARootPageAfterTheWindowNarrows) {
  ShellHost& host = KeptHost();
  host.SelectNavTab(NavTab::Home);
  host.SelectNavTab(NavTab::Me); // the desktop rail's Me
  host.State().column_layout = ColumnLayout::Stacked;
  host.State().rail = false;
  ShellLayout::SyncColumnLayoutString(host.State());
  EXPECT_TRUE(host.SettingsHomeRootShown());
  EXPECT_FALSE(host.HandleDismiss()) << "Settings is a tab's first page: the platform's back";
  EXPECT_EQ(host.State().nav_tab, NavTab::Me);
}

TEST(ShellHostPhoneTabsTest, AChatShownAgainWithItsTabSaysSo) {
  ShellHost& host = PhoneHost(NavTab::Home);
  OpenChat(host);
  int shown_again = 0;
  bool open_when_told = false;
  std::string thread_told;
  host.SetOnCompactChatShownAgain([&](const std::string& thread_id) {
    ++shown_again;
    thread_told = thread_id;
    open_when_told = ShellLayout::WhichPanesVisible(host.State()).compact_chat_overlay;
  });
  host.SelectNavTab(NavTab::Me);
  EXPECT_EQ(shown_again, 0) << "Settings shows";
  host.SelectNavTab(NavTab::Home);
  EXPECT_EQ(shown_again, 1) << "the chat's messages are read now (ChatController::OnCompactChatShownAgain)";
  EXPECT_TRUE(open_when_told);
  EXPECT_EQ(thread_told, "chat-1") << "the chat's route: the thread it showed";
  host.SelectNavTab(NavTab::Sessions); // any tab left and picked again (projects/nav-stacks NV002)
  EXPECT_EQ(shown_again, 1);
  host.SelectNavTab(NavTab::Home);
  EXPECT_EQ(shown_again, 2);
  EXPECT_EQ(thread_told, "chat-1");

  ShellHost& no_chat = PhoneHost(NavTab::Sessions);
  int told = 0;
  no_chat.SetOnCompactChatShownAgain([&told](const std::string&) { ++told; });
  no_chat.SelectNavTab(NavTab::Me);
  no_chat.SelectNavTab(NavTab::Sessions);
  EXPECT_EQ(told, 0) << "no chat was left open";
}

// The wiring the shell callback needs (ChatController needs the whole app to run): Application passes it on, and the
// chat reads the thread, refreshes it and lands on its newest message, as opening it does.
TEST(ShellHostPhoneTabsTest, TheChatShownAgainIsMarkedRead) {
  const auto read = [](const char* relative) {
    std::ifstream in(std::string(PP_SOURCE_DIR) + "/" + relative, std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    std::string text = buffer.str();
    std::erase(text, '\r'); // a Windows checkout has CRLF line ends
    return text;
  };
  EXPECT_NE(read("src/app/Application.cpp").find("chat.OnCompactChatShownAgain(thread_id);"), std::string::npos);
  const std::string chat = read("src/present/chat/ChatController.cpp");
  const size_t at = chat.find("void ChatController::OnCompactChatShownAgain(const std::string& route_thread_id) {");
  ASSERT_NE(at, std::string::npos);
  const std::string body = chat.substr(at, chat.find("\n}\n", at) - at);
  EXPECT_NE(body.find("presenter_.MarkRead(thread_id);"), std::string::npos);
  EXPECT_NE(body.find("RefreshFromMessaging();"), std::string::npos);
  EXPECT_NE(body.find("scroller_.RequestScrollToLatest();"), std::string::npos);
  EXPECT_NE(body.find("ShellCloseChat();"), std::string::npos) << "a thread gone meanwhile: the list shows";
}

TEST(ShellHostPhoneTabsTest, ASecondTapOnTheAiTabDoesNotOpenTheAiList) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  host.OnNavTabClicked("home");
  EXPECT_EQ(host.State().nav_tab, NavTab::Home);
  EXPECT_FALSE(host.State().ai_drawer_open) << "the first tap only goes to the AI page";
  host.OnNavTabClicked("home");
  EXPECT_FALSE(host.State().ai_drawer_open) << "a second tap stays on the AI page";
  host.OpenAiDrawer();
  EXPECT_TRUE(host.State().ai_drawer_open) << "the drawer still opens from its own entry";
  host.CloseAiDrawer();
  EXPECT_FALSE(host.State().ai_drawer_open);

  OpenChat(host);
  host.OnNavTabClicked("home");
  EXPECT_FALSE(host.State().ai_drawer_open) << "not over an open AI chat";
}

TEST(ShellHostPhoneTabsTest, TheAiDrawerFlagNeverSurvivesATabSwitch) {
  for (const NavTab to : {NavTab::Home, NavTab::Sessions, NavTab::Me}) { // a phone's tabs: Contacts is a page
    ShellHost& host = PhoneHost(NavTab::Home);
    host.OpenAiDrawer();
    ASSERT_TRUE(host.State().ai_drawer_open);
    host.SelectNavTab(to);
    EXPECT_FALSE(host.State().ai_drawer_open) << ShellLayout::NavTabString(to);
  }
  ShellHost& cleared = PhoneHost(NavTab::Home);
  cleared.OpenAiDrawer();
  cleared.ClearTabContext();
  EXPECT_FALSE(cleared.State().ai_drawer_open) << "the tab's context goes with it";
}

// The class befriends this name in its own namespace.
namespace pp::dude::view {

// Reaches ShellHost's private call answer handlers (a friend of the class).
struct ShellHostTestAccess {
  static void Accept(ShellHost& host) { host.CallAccept(); }
  static void AcceptVoice(ShellHost& host) { host.CallAcceptVoice(); }
  static void AcceptCharge(ShellHost& host) { host.CallAcceptCharge(); }
  static void Decline(ShellHost& host) { host.CallDecline(); }
  static void PinGatePaste(ShellHost& host) { host.PinGatePaste(); }
  static void PinGateClearPayload(ShellHost& host) { host.PinGateClearPayload(); }
  // The tap cover's clock and the app's foreground, faked; the queued SyncLayout run as the UI queue would.
  static void FakeTapCoverEnv(ShellHost& host, NotificationTapCover::Clock::time_point* now, bool* foreground,
                              bool* os_modal) {
    host.tap_cover_now_ = [now]() { return *now; };
    host.tap_cover_foreground_ = [foreground]() { return *foreground; };
    host.tap_cover_os_modal_ = [os_modal]() { return *os_modal; };
  }
  /** The host outlives the test (KeptHost): the fakes and a hold still armed go with the test. */
  static void ClearTapCoverEnv(ShellHost& host) {
    host.tap_cover_.Release();
    host.tap_cover_release_after_sync_ = false;
    host.tap_cover_now_ = nullptr;
    host.tap_cover_foreground_ = nullptr;
    host.tap_cover_os_modal_ = nullptr;
    host.tapped_chat_opening_ = false;
  }
  static void RunPendingSync(ShellHost& host) { host.FlushPendingSyncLayout(); }
  static bool ChatSlidesIn(const ShellHost& host) { return host.page_enter_pending_id_ == "shell-chat-overlay"; }
  /** The window turns `window_dp` wide, as a frame finds it (ShellHost::OnFrame). */
  static void ResizeTo(ShellHost& host, const float window_dp) {
    const bool rail_before = host.state_.rail;
    ShellLayout::ApplyWindowWidth(host.state_, window_dp);
    host.OnLayoutChanged(rail_before);
  }
};

} // namespace pp::dude::view

// A layout change keeps every tab's stack (adaptive-layout AL002): the chat and the pages come back with their tabs.
TEST(ShellHostPhoneTabsTest, GoingWideAndBackKeepsEveryTabsStack) {
  ShellHost& host = PhoneHost(NavTab::Home);
  std::vector<std::string> popped;
  host.SetOnTransientPopped([&popped](const std::string& key, int) { popped.push_back(key); });
  const int ai_page = host.PushTransient({.key = "contact_detail"});
  host.SelectNavTab(NavTab::Sessions);
  OpenChat(host);
  const int shown_page = host.PushTransient({.key = "group_info"});
  ShellHostTestAccess::ResizeTo(host, 1280.f);
  EXPECT_TRUE(popped.empty());
  EXPECT_TRUE(host.HasTransient(ai_page)) << "the AI tab keeps its page";
  EXPECT_TRUE(host.HasTransient(shown_page));
  EXPECT_EQ(ShellLayout::ColumnKey(host.State()), "group_info") << "in the detail column";
  EXPECT_TRUE(ShellLayout::StackOf(host.State(), NavTab::Sessions).HasChat()) << "the chat stays under it";
  ShellHostTestAccess::ResizeTo(host, 390.f);
  EXPECT_TRUE(popped.empty());
  EXPECT_TRUE(ShellLayout::ChatOpen(host.State()));
  host.SetOnTransientPopped(nullptr);
}

// The phone has no Contacts tab: going narrow on it shows Chats with the list pushed and what was beside the list over
// it; going wide again makes that the Contacts tab once more.
TEST(ShellHostPhoneTabsTest, TheContactsTabAndThePhonesContactsPageMapOntoEachOther) {
  ShellHost& host = KeptHost();
  host.SelectNavTab(NavTab::Contacts);
  std::vector<std::string> popped;
  std::vector<std::string> shown;
  host.SetOnTransientPopped([&popped](const std::string& key, int) { popped.push_back(key); });
  host.SetOnPageShown([&shown](const std::string& key, int) { shown.push_back(key); });
  const int person = host.ShowPage({.key = "contact_detail"});

  ShellHostTestAccess::ResizeTo(host, 390.f);
  EXPECT_EQ(host.State().nav_tab, NavTab::Sessions);
  const NavStack& chats = ShellLayout::Stack(host.State());
  ASSERT_EQ(chats.PageCount(), 2u);
  EXPECT_EQ(chats.TopPage()->id, person) << "the person over the list";
  EXPECT_EQ(chats.PageUnderTopPage()->spec.key, "contacts");
  EXPECT_TRUE(chats.PageUnderTopPage()->spec.hides_tab_bar);
  EXPECT_NE(std::find(shown.begin(), shown.end(), "contacts"), shown.end()) << "the list's owner learns its page";
  EXPECT_TRUE(popped.empty());

  ShellHostTestAccess::ResizeTo(host, 1280.f);
  EXPECT_EQ(host.State().nav_tab, NavTab::Contacts);
  EXPECT_EQ(popped, std::vector<std::string>{"contacts"}) << "the tab shows the list now";
  EXPECT_FALSE(ShellLayout::StackOf(host.State(), NavTab::Sessions).HasPages());
  EXPECT_EQ(ShellLayout::ColumnKey(host.State()), "contact_detail");
  EXPECT_TRUE(host.HasTransient(person)) << "the same page, its id kept both ways";
  EXPECT_FALSE(ShellLayout::ColumnBackShown(host.State())) << "a pick again, beside the list";
  host.SetOnTransientPopped(nullptr);
  host.SetOnPageShown(nullptr);
}

namespace pbr {

namespace {

CallChromeSnapshot Ring(const bool awaiting) {
  CallChromeSnapshot snapshot;
  snapshot.ring.active = true;
  snapshot.ring.awaiting_invite = awaiting;
  return snapshot;
}

bool PinLayerHasOverCall(ShellHost& host) {
  return ShellLayoutRml(host.State(), false, "").PinGate().find("shell-pin-gate--over-call") != std::string::npos;
}

} // namespace

// The unlock layer follows the awaiting page: the class is there while it is up and gone when it goes, whichever came
// first (the layer is remounted on the flip; here the markup it would mount is checked).
TEST(ShellHostCallRingTest, ThePinLayerClassFollowsTheAwaitingFlag) {
  ShellHost& host = PhoneHost(NavTab::Home);
  PinGateState pin;
  pin.active = true;
  pin.unlock_mode = true;
  host.ApplyPinGateState(pin);
  EXPECT_FALSE(PinLayerHasOverCall(host));
  host.ApplyCallChromeSnapshot(Ring(true), CallChromeUpdate::Remount);
  EXPECT_TRUE(host.State().call_ring.awaiting_invite);
  EXPECT_TRUE(PinLayerHasOverCall(host)) << "PIN card was already up when the page came";
  host.ApplyCallChromeSnapshot(Ring(false), CallChromeUpdate::Remount);
  EXPECT_FALSE(PinLayerHasOverCall(host)) << "a real ring: the card is back in the middle";
  host.ApplyCallChromeSnapshot(Ring(true), CallChromeUpdate::Remount);
  host.ApplyCallChromeSnapshot(CallChromeSnapshot{}, CallChromeUpdate::Remount);
  EXPECT_FALSE(PinLayerHasOverCall(host)) << "the page ended while the card was up";
}

/** A 1:1 call's failure page: kept with no call behind it (`kept`), or the failed call still open. */
CallChromeSnapshot FailedPage(const bool kept) {
  CallChromeSnapshot snapshot;
  snapshot.in_progress.active = true;
  snapshot.in_progress.phone_failed = true;
  snapshot.in_progress.offer_redial = true;
  snapshot.in_progress.show_retry = true;
  snapshot.in_progress.failed_kept = kept;
  return snapshot;
}

// DEV/PLAN-call-failed-redial.md 6: the kept failed page is a page, not a call going on: back / Escape is its Try later.
TEST(ShellHostFailedPageTest, BackOnTheKeptFailedPageIsTryLater) {
  for (const bool phone : {true, false}) {
    ShellHost& host = phone ? PhoneHost(NavTab::Home) : KeptHost();
    int leaves = 0;
    CallChromeActions ports;
    ports.leave_active = [&]() { ++leaves; };
    host.BindCallActions(std::move(ports));
    host.ApplyCallChromeSnapshot(FailedPage(/*kept=*/true), CallChromeUpdate::Remount);
    EXPECT_NE(ShellInterruption::Top(host.State()), InterruptionKind::LiveSessionOn) << "no call going on";
    EXPECT_TRUE(host.HandleDismiss()) << (phone ? "phone back" : "desktop Escape");
    EXPECT_EQ(leaves, 1) << (phone ? "phone" : "desktop");
    host.BindCallActions({});
  }
}

// The failed call still open: back stays what it was (the shell does not take it: the phone minimises the app).
TEST(ShellHostFailedPageTest, BackOnAFailedCallStillOpenIsAsBefore) {
  ShellHost& host = PhoneHost(NavTab::Home);
  int leaves = 0;
  CallChromeActions ports;
  ports.leave_active = [&]() { ++leaves; };
  host.BindCallActions(std::move(ports));
  host.ApplyCallChromeSnapshot(FailedPage(/*kept=*/false), CallChromeUpdate::Remount);
  EXPECT_EQ(ShellInterruption::Top(host.State()), InterruptionKind::LiveSessionOn);
  EXPECT_FALSE(host.HandleDismiss());
  EXPECT_EQ(leaves, 0);
  host.BindCallActions({});
}

/** A connected group call of us ("11") and two others, with `spotlit` (a roster row's stream_id, or empty: the grid). */
CallChromeSnapshot GroupCallSnapshot(const std::string& spotlit) {
  CallChromeSnapshot snapshot;
  snapshot.in_progress.active = true;
  snapshot.in_progress.show_roster = true;
  snapshot.in_progress.mode = CallChromeMode::Immersive;
  snapshot.in_progress.roster.resize(3);
  snapshot.in_progress.roster[0].is_local = true;
  snapshot.in_progress.roster[0].stream_id = "11";
  snapshot.in_progress.roster[1].stream_id = "22";
  snapshot.in_progress.roster[2].stream_id = "33";
  snapshot.in_progress.spotlight_stream = spotlit.c_str();
  return snapshot;
}

// 2026-12: back / Escape on a group call with someone spotlit returns to the grid (phone back and desktop Escape),
// one press doing that one thing; with the grid showing, back is what it was.
TEST(ShellHostGroupSpotlightTest, BackOnASpotlitGroupCallReturnsToTheGrid) {
  for (const bool phone : {true, false}) {
    ShellHost& host = phone ? PhoneHost(NavTab::Home) : KeptHost();
    int grids = 0;
    CallChromeActions ports;
    ports.spotlight_grid = [&]() { ++grids; };
    host.BindCallActions(std::move(ports));
    host.ApplyCallChromeSnapshot(GroupCallSnapshot("22"), CallChromeUpdate::Remount);
    EXPECT_TRUE(host.HandleDismiss()) << (phone ? "phone back" : "desktop Escape");
    EXPECT_EQ(grids, 1) << (phone ? "phone" : "desktop");
    host.ApplyCallChromeSnapshot(GroupCallSnapshot(""), CallChromeUpdate::Remount);
    host.HandleDismiss();
    EXPECT_EQ(grids, 1) << "the grid is showing: no spotlight to leave";
    host.BindCallActions({});
    host.ApplyCallChromeSnapshot(CallChromeSnapshot{}, CallChromeUpdate::Remount);
  }
}

// A dialog that is open closes first; the spotlight is left on the next press.
TEST(ShellHostGroupSpotlightTest, AnOpenDialogClosesBeforeTheSpotlight) {
  ShellHost& host = KeptHost();
  int grids = 0;
  CallChromeActions ports;
  ports.spotlight_grid = [&]() { ++grids; };
  host.BindCallActions(std::move(ports));
  host.ApplyCallChromeSnapshot(GroupCallSnapshot("22"), CallChromeUpdate::Remount);
  host.State().dialog.active = true;
  host.State().dialog.show_cancel = true;
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_EQ(grids, 0) << "the dialog took this press";
  EXPECT_FALSE(host.State().dialog.active);
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_EQ(grids, 1);
  host.BindCallActions({});
  host.ApplyCallChromeSnapshot(CallChromeSnapshot{}, CallChromeUpdate::Remount);
}

// A 1:1 call never has a spotlight to leave (its big picture is the peer): back is what it was.
TEST(ShellHostGroupSpotlightTest, BackOnAOneToOneCallIsUnchanged) {
  ShellHost& host = PhoneHost(NavTab::Home);
  int grids = 0;
  CallChromeActions ports;
  ports.spotlight_grid = [&]() { ++grids; };
  host.BindCallActions(std::move(ports));
  CallChromeSnapshot pair = GroupCallSnapshot("22");
  pair.in_progress.show_roster = false;
  host.ApplyCallChromeSnapshot(pair, CallChromeUpdate::Remount);
  EXPECT_FALSE(host.HandleDismiss());
  EXPECT_EQ(grids, 0);
  host.BindCallActions({});
  host.ApplyCallChromeSnapshot(CallChromeSnapshot{}, CallChromeUpdate::Remount);
}

TEST(ShellHostFailedPageTest, UnderTheKeptPageALayerIsTheTopNotACall) {
  ShellState state;
  state.call_in_progress = FailedPage(/*kept=*/true).in_progress;
  state.overlay_stack.push_back({1, OverlayKind::Generic, "dialog", "views/dialog.rml", {}});
  EXPECT_EQ(ShellInterruption::Top(state), InterruptionKind::OverlayLayer);
  state.call_in_progress.failed_kept = false;
  EXPECT_EQ(ShellInterruption::Top(state), InterruptionKind::OverlayLayer)
      << "the desktop: a layer over a call going on is the top";
  state.column_layout = ColumnLayout::Stacked;
  state.rail = false;
  EXPECT_EQ(ShellInterruption::Top(state), InterruptionKind::LiveSessionOn) << "the phone: a call going on, as before";
}

// The desktop's call covers the window only while its picture fills it, and nothing is open over that.
TEST(ShellHostFailedPageTest, OnTheDesktopACallIsTheTopOnlyWhileItsPictureFillsTheWindow) {
  ShellState state;
  state.column_layout = ColumnLayout::Split;
  state.rail = true;
  state.call_in_progress.active = true;
  EXPECT_EQ(ShellInterruption::Top(state), InterruptionKind::None);
  state.call_picture = CallPicture::FillWindow;
  EXPECT_EQ(ShellInterruption::Top(state), InterruptionKind::LiveSessionOn);
  state.dialog.active = true;
  EXPECT_EQ(ShellInterruption::Top(state), InterruptionKind::Dialog);
}

// A phone's call minimised to its chip covers nothing: the stack bar's back (and the system's) closes the page under
// it. Full screen (expanded or immersive), the call is the top as before, and back leaves the pages alone.
TEST(ShellHostCallBackTest, OnAPhoneAMinimisedCallLeavesTheBackToThePageUnderIt) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  host.PushTransient({.key = "contact_detail"});
  CallChromeSnapshot call;
  call.in_progress.active = true;
  for (const CallChromeMode mode : {CallChromeMode::Expanded, CallChromeMode::Immersive}) {
    SCOPED_TRACE(CallChromeModeName(mode));
    call.in_progress.mode = mode;
    host.ApplyCallChromeSnapshot(call, CallChromeUpdate::Remount);
    EXPECT_EQ(ShellInterruption::Top(host.State()), InterruptionKind::LiveSessionOn) << "the call is full screen";
    EXPECT_FALSE(host.RequestDismiss(DismissStyle::Instant));
    EXPECT_EQ(ShellLayout::Stack(host.State()).PageCount(), 1u) << "the page under the call stays";
  }
  call.in_progress.mode = CallChromeMode::Minimized;
  host.ApplyCallChromeSnapshot(call, CallChromeUpdate::Remount);
  EXPECT_EQ(ShellInterruption::Top(host.State()), InterruptionKind::Transient) << "the chip covers nothing";
  EXPECT_TRUE(host.State().stack_back_shown);
  EXPECT_TRUE(host.RequestDismiss(DismissStyle::Instant)) << "the stack bar's back";
  EXPECT_EQ(ShellLayout::Stack(host.State()).PageCount(), 0u);
  host.ApplyCallChromeSnapshot(CallChromeSnapshot{}, CallChromeUpdate::Remount);
}

TEST(ShellHostCallRingTest, TheAnswersDoNothingWhileAwaitingTheInviteAndActOtherwise) {
  ShellHost& host = PhoneHost(NavTab::Home);
  int accepts = 0;
  int voice = 0;
  int charge = 0;
  int declines = 0;
  CallChromeActions ports;
  ports.accept_incoming = [&]() { ++accepts; };
  ports.accept_incoming_voice_only = [&]() { ++voice; };
  ports.accept_incoming_with_charge = [&]() { ++charge; };
  ports.decline_incoming = [&]() { ++declines; };
  host.BindCallActions(std::move(ports));

  host.ApplyCallChromeSnapshot(Ring(true), CallChromeUpdate::Remount);
  ShellHostTestAccess::Accept(host);
  ShellHostTestAccess::AcceptVoice(host);
  ShellHostTestAccess::AcceptCharge(host);
  ShellHostTestAccess::Decline(host);
  EXPECT_EQ(accepts + voice + charge + declines, 0);

  host.ApplyCallChromeSnapshot(Ring(false), CallChromeUpdate::DirtyOnly);
  ShellHostTestAccess::Accept(host);
  ShellHostTestAccess::AcceptVoice(host);
  ShellHostTestAccess::AcceptCharge(host);
  ShellHostTestAccess::Decline(host);
  EXPECT_EQ(accepts, 1);
  EXPECT_EQ(voice, 1);
  EXPECT_EQ(charge, 1);
  EXPECT_EQ(declines, 1);
}

// A notification tap that brought the app up for a chat (NotificationTapCover): the first frame after the transition is
// the cover (the startup one) or the chat, never the page left behind; the hold is bounded; a call is never covered.
namespace {

struct TapCoverHost {
  ShellHost& host;
  NotificationTapCover::Clock::time_point now{};
  bool foreground = true;
  bool os_modal = false;

  explicit TapCoverHost(const NavTab tab) : host(PhoneHost(tab)) {
    ShellHostTestAccess::FakeTapCoverEnv(host, &now, &foreground, &os_modal);
    host.SettleStartupCoverArm(); // the app has been running: no start's logo
  }
  ~TapCoverHost() { ShellHostTestAccess::ClearTapCoverEnv(host); }
  TapCoverHost(const TapCoverHost&) = delete;
  TapCoverHost& operator=(const TapCoverHost&) = delete;
  bool Covered() const { return host.State().startup_cover_visible; }
  /** The tapped chat opens as OpenTappedThread does it: bracketed, so only this open skips the slide-in. */
  void OpenTappedChat() {
    host.SetTappedChatOpening(true);
    OpenChat(host);
    host.SetTappedChatOpening(false);
  }
};

PaneSpec Sheet(const char* key) {
  PaneSpec spec;
  spec.key = key;
  spec.rml_path = "views/dialog.rml";
  spec.page_sheet = true;
  return spec;
}

} // namespace

TEST(ShellHostTapCoverTest, ATapFromSettingsShowsTheCoverThenTheChatWithNoPageInBetween) {
  TapCoverHost t(NavTab::Me);
  t.foreground = false; // the tap comes in ahead of the foreground
  ASSERT_FALSE(t.Covered());
  t.host.PushLocalBack("settings_detail", []() {}); // a settings page open
  t.host.PushLayer(Sheet("ask_ai"));                // and the Ask-AI sheet over it
  t.host.ArmTapCover();
  EXPECT_TRUE(t.Covered()) << "in place before the first resumed frame";
  t.foreground = true;
  t.host.TickTapCover(t.now); // the first resumed frame (ShellHost::Update)
  EXPECT_TRUE(t.Covered()) << "the first frame is the cover, not Settings";

  // The tapped chat is known (ChatController::OpenTappedThread).
  t.host.ClearForTappedChat();
  EXPECT_EQ(t.host.State().nav_tab, NavTab::Sessions);
  EXPECT_TRUE(t.host.State().overlay_stack.empty()) << "the sheet went";
  EXPECT_TRUE(t.host.HasLocalBack("settings_detail")) << "Settings keeps its page for the way back, unseen";
  t.OpenTappedChat();
  EXPECT_FALSE(ShellHostTestAccess::ChatSlidesIn(t.host)) << "no slide-in over the page left behind";
  t.host.ReleaseTapCover();
  EXPECT_TRUE(t.Covered()) << "until the layout showing the chat is built";
  ShellHostTestAccess::RunPendingSync(t.host);
  EXPECT_FALSE(t.Covered());
  EXPECT_FALSE(t.host.TapCoverArmed());
  EXPECT_TRUE(ShellLayout::WhichPanesVisible(t.host.State()).compact_chat_overlay) << "the chat is what shows";
  t.host.ReleaseTapCover(); // consumed once: a second release changes nothing
  EXPECT_FALSE(t.Covered());
}

TEST(ShellHostTapCoverTest, PushedPagesOnTheChatsTabGoAndAnOpenChatIsReused) {
  TapCoverHost t(NavTab::Sessions);
  OpenChat(t.host); // another chat open
  PaneSpec new_chat;
  new_chat.key = "new_chat";
  new_chat.rml_path = "views/new_chat.rml";
  t.host.PushTransient(new_chat);
  ASSERT_TRUE(ShellLayout::Stack(t.host.State()).HasPages());
  t.host.ArmTapCover();
  t.host.ClearForTappedChat();
  EXPECT_FALSE(ShellLayout::Stack(t.host.State()).HasPages()) << "New chat went";
  EXPECT_TRUE(ShellLayout::ChatOpen(t.host.State())) << "the chat page stays for the tapped chat";
  EXPECT_EQ(t.host.State().nav_tab, NavTab::Sessions);
}

TEST(ShellHostTapCoverTest, TheHoldIsBoundedThenTheAppIsAsToday) {
  TapCoverHost t(NavTab::Me);
  t.foreground = false;
  t.host.ArmTapCover();
  t.now += std::chrono::seconds(30); // the phone's own unlock between the tap and the foreground
  t.host.TickTapCover(t.now);
  EXPECT_TRUE(t.Covered()) << "no clock before the foreground";
  t.foreground = true;
  t.host.TickTapCover(t.now);
  t.now += NotificationTapCover::kHold - std::chrono::milliseconds(1);
  t.host.TickTapCover(t.now);
  EXPECT_TRUE(t.Covered());
  t.now += std::chrono::milliseconds(1);
  t.host.TickTapCover(t.now);
  EXPECT_FALSE(t.Covered()) << "never blank for good: the page left behind";
  EXPECT_FALSE(t.host.TapCoverArmed());
  // The chat syncing later opens as today: nothing the person opened meanwhile is closed.
  t.host.PushLayer(Sheet("ask_ai"));
  t.host.ClearForTappedChat();
  EXPECT_EQ(t.host.State().overlay_stack.size(), 1u);
  EXPECT_EQ(t.host.State().nav_tab, NavTab::Me);
  t.host.CloseLayer();
}

TEST(ShellHostTapCoverTest, ANormalForegroundingChangesNothing) {
  TapCoverHost t(NavTab::Me);
  t.host.PushLayer(Sheet("ask_ai"));
  t.host.ReconcileStartupCover();
  EXPECT_FALSE(t.Covered()) << "the page left is what shows";
  t.host.ClearForTappedChat();
  EXPECT_EQ(t.host.State().overlay_stack.size(), 1u) << "no tap: nothing closes";
  EXPECT_EQ(t.host.State().nav_tab, NavTab::Me);
  t.host.CloseLayer();
  TapCoverHost chats(NavTab::Sessions);
  OpenChat(chats.host);
  EXPECT_TRUE(ShellHostTestAccess::ChatSlidesIn(chats.host)) << "a chat picked by hand still slides in";
}

TEST(ShellHostTapCoverTest, ThePinGateStaysOnTopAndTheHoldStartsAfterIt) {
  TapCoverHost t(NavTab::Sessions);
  PinGateState pin;
  pin.active = true;
  t.host.ApplyPinGateState(pin);
  t.host.ArmTapCover();
  EXPECT_FALSE(t.Covered()) << "the PIN gate is what shows";
  t.now += std::chrono::seconds(40); // a slow PIN entry
  t.host.TickTapCover(t.now);
  t.host.ApplyPinGateState(PinGateState{});
  t.host.TickTapCover(t.now); // the first frame after the PIN gate: the hold's clock starts
  EXPECT_TRUE(t.Covered()) << "after the PIN: the cover, not the page left behind";
  t.now += NotificationTapCover::kHold - std::chrono::milliseconds(1);
  t.host.TickTapCover(t.now);
  EXPECT_TRUE(t.Covered()) << "the hold counts from the PIN gate's close";
  t.host.ReleaseTapCover();
  ShellHostTestAccess::RunPendingSync(t.host);
  EXPECT_FALSE(t.Covered());
}

TEST(ShellHostTapCoverTest, ACallIsNeverCovered) {
  TapCoverHost t(NavTab::Sessions);
  t.host.ArmTapCover();
  ASSERT_TRUE(t.Covered());
  t.host.ApplyCallChromeSnapshot(Ring(false), CallChromeUpdate::Remount);
  EXPECT_FALSE(t.Covered()) << "a ring shows, at once";
  t.host.TickTapCover(t.now); // the next frame drops the arm for good
  EXPECT_FALSE(t.host.TapCoverArmed());
  t.host.ApplyCallChromeSnapshot(CallChromeSnapshot{}, CallChromeUpdate::Remount);
  EXPECT_FALSE(t.Covered()) << "not back once the ring ends";

  // A call minimised to its chip counts as a call shown: the tap is not held, nothing over it is cleared.
  CallChromeSnapshot minimised;
  minimised.in_progress.active = true;
  minimised.in_progress.mode = CallChromeMode::Minimized;
  t.host.ApplyCallChromeSnapshot(minimised, CallChromeUpdate::Remount);
  EXPECT_TRUE(ProjectShellChromeSnapshot(t.host.State()).call_shown);
  t.host.ArmTapCover(); // even if armed, the call wins at once
  EXPECT_FALSE(t.Covered());
  t.host.ApplyCallChromeSnapshot(CallChromeSnapshot{}, CallChromeUpdate::Remount);
}

TEST(ShellHostTapCoverTest, ReconcilingOnlyReadsTheStateTheFrameTickOwnsTheClock) {
  TapCoverHost t(NavTab::Sessions);
  t.host.ArmTapCover();
  t.host.TickTapCover(t.now); // the hold's clock starts
  t.now += NotificationTapCover::kHold + std::chrono::seconds(5);
  t.host.ReconcileStartupCover();
  t.host.ReconcileStartupCover();
  EXPECT_TRUE(t.host.TapCoverArmed()) << "a reconcile never expires the hold, whoever calls it first";
  EXPECT_TRUE(t.Covered());
  t.host.TickTapCover(t.now);
  EXPECT_FALSE(t.host.TapCoverArmed());
  EXPECT_FALSE(t.Covered());
}

TEST(ShellHostTapCoverTest, OnlyTheTappedChatsOpenSkipsTheSlideInAnotherOneDuringTheHoldStillSlides) {
  TapCoverHost t(NavTab::Sessions);
  t.host.ArmTapCover();
  OpenChat(t.host); // a chat picked by hand while the cover holds
  EXPECT_TRUE(ShellHostTestAccess::ChatSlidesIn(t.host));
  TapCoverHost tapped(NavTab::Sessions);
  tapped.host.ArmTapCover();
  tapped.OpenTappedChat();
  EXPECT_FALSE(ShellHostTestAccess::ChatSlidesIn(tapped.host));
}

TEST(ShellHostTapCoverTest, AReleaseDeferredBehindAPendingLayoutIsNotLostWhenTheHostIsReinitialised) {
  TapCoverHost t(NavTab::Sessions);
  t.host.ArmTapCover();
  t.OpenTappedChat(); // a layout sync is now pending
  t.host.ReleaseTapCover();
  ASSERT_TRUE(t.Covered()) << "deferred until the layout is built";
  t.host.Initialize(nullptr); // the re-init drops the pending sync without flushing it
  EXPECT_FALSE(t.host.TapCoverArmed());
  EXPECT_FALSE(t.Covered()) << "not up until the hold's end";
}

TEST(ShellHostTapCoverTest, EveryPageTheTapClosesIsToldItIsGone) {
  TapCoverHost t(NavTab::Sessions);
  std::vector<std::string> popped;
  t.host.SetOnTransientPopped([&popped](const std::string& key, int) { popped.push_back(key); });
  PaneSpec contact;
  contact.key = "add_contact";
  contact.rml_path = "views/dialog.rml";
  PaneSpec new_chat;
  new_chat.key = "new_chat";
  new_chat.rml_path = "views/new_chat.rml";
  t.host.PushTransient(contact);
  t.host.PushTransient(new_chat);
  t.host.ArmTapCover();
  t.host.ClearForTappedChat();
  t.host.SetOnTransientPopped(nullptr);
  EXPECT_EQ(popped, (std::vector<std::string>{"new_chat", "add_contact"})) << "top first, through the normal pop";
  EXPECT_FALSE(ShellLayout::Stack(t.host.State()).HasPages());
}

TEST(ShellHostTapCoverTest, NothingIsClosedAroundACallThePinGateOrASystemModal) {
  TapCoverHost modal(NavTab::Me);
  modal.host.PushLayer(Sheet("ask_ai"));
  modal.host.ArmTapCover();
  modal.os_modal = true; // the Save dialog / share sheet is up
  modal.host.ClearForTappedChat();
  EXPECT_EQ(modal.host.State().overlay_stack.size(), 1u);
  EXPECT_EQ(modal.host.State().nav_tab, NavTab::Me);
  modal.os_modal = false;
  modal.host.ClearForTappedChat();
  EXPECT_TRUE(modal.host.State().overlay_stack.empty()) << "no modal: it goes";

  TapCoverHost pin(NavTab::Me);
  pin.host.PushLayer(Sheet("ask_ai"));
  pin.host.ArmTapCover();
  PinGateState gate;
  gate.active = true;
  pin.host.ApplyPinGateState(gate);
  pin.host.ClearForTappedChat();
  EXPECT_EQ(pin.host.State().overlay_stack.size(), 1u) << "the unlock gate is not a page to tear down";
  pin.host.ApplyPinGateState(PinGateState{});
  pin.host.CloseLayer();

  TapCoverHost call(NavTab::Me);
  call.host.PushLayer(Sheet("ask_ai"));
  call.host.ArmTapCover();
  call.host.ApplyCallChromeSnapshot(Ring(false), CallChromeUpdate::Remount);
  call.host.ClearForTappedChat();
  EXPECT_EQ(call.host.State().overlay_stack.size(), 1u) << "a ringing call's screen is never dismissed";
  call.host.ApplyCallChromeSnapshot(CallChromeSnapshot{}, CallChromeUpdate::Remount);
  call.host.CloseLayer();
}

TEST(ShellHostCallRingTest, TheStartupCoverIsNotShownOverAnActiveRing) {
  ShellHost& host = KeptHost();
  host.ReconcileStartupCover();
  EXPECT_TRUE(host.State().startup_cover_visible) << "cold start: the logo cover";
  host.ApplyCallChromeSnapshot(Ring(true), CallChromeUpdate::Remount);
  EXPECT_FALSE(host.State().startup_cover_visible);
  host.ApplyCallChromeSnapshot(CallChromeSnapshot{}, CallChromeUpdate::Remount);
}

// "Send run logs" (DEV/PLAN-send-run-logs.md step 1): text pasted on the PIN gate (a recovery phrase, a transfer code)
// never reaches the log, at the lowest log level. The other gui sentinels: run_log_sentinel_test.cpp.
namespace {
class ClipboardSystem : public ui::SystemInterface {
public:
  double GetElapsedTime() override { return 0.0; }
  void GetClipboardText(ui::String& text) override { text = clipboard.c_str(); }
  std::string clipboard;
};
} // namespace

TEST(RunLogSentinelPasteTest, TextPastedOnThePinGateIsNeverLogged) {
  run_log_sentinel::Capture& capture = run_log_sentinel::Capture::Start();
  ClipboardSystem system;
  ui::SetSystemInterface(&system);
  ShellHost host;
  // A short paste (a phrase, shown in the box) and a long one (a transfer code, kept out of the box).
  system.clipboard = std::string("alpha bravo ") + run_log_sentinel::kSentinel;
  ShellHostTestAccess::PinGatePaste(host);
  EXPECT_FALSE(host.State().pin_gate.link_payload.empty() && host.State().pin_gate.link_payload_full.empty())
      << "the paste was read";
  system.clipboard = std::string(8000, 'k') + run_log_sentinel::kSentinel;
  ShellHostTestAccess::PinGatePaste(host);
  ShellHostTestAccess::PinGateClearPayload(host);
  ui::SetSystemInterface(nullptr);
  capture.ExpectNoSentinel();
}

// The new device's link page: Paste with an empty clipboard, or with text that holds no reply code, says so on the page
// (the existing "paste is empty" / "not a code from your main device" lines); a pasted reply clears the line, and an
// offer pasted where a reply is wanted is refused.
TEST(LinkPagePasteTest, AnEmptyOrCodelessPasteShowsTheMessageAndAReplyIsKept) {
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  LocalizationService::Instance().SetPreferredLanguage("en");
  ClipboardSystem system;
  ui::SetSystemInterface(&system);
  ShellHost host;
  PinGateActionPorts ports;
  ports.holds_link_reply = HoldsLinkReply; // what the app binds (MakePinGateActionPorts)
  host.BindPinGateActions(std::move(ports));
  host.State().pin_gate.link_paste_mode = true;
  const ByteVector payload(40, 0x01);
  system.clipboard = "";
  ShellHostTestAccess::PinGatePaste(host);
  EXPECT_EQ(std::string(host.State().pin_gate.error.c_str()), Tr("pin.link_paste_empty"));
  EXPECT_FALSE(host.State().pin_gate.payload_hidden);
  system.clipboard = "hello, here is nothing";
  ShellHostTestAccess::PinGatePaste(host);
  EXPECT_EQ(std::string(host.State().pin_gate.error.c_str()), Tr("pin.link_err_unreadable"));
  EXPECT_FALSE(host.State().pin_gate.payload_hidden);
  EXPECT_TRUE(host.State().pin_gate.link_payload.empty() && host.State().pin_gate.link_payload_full.empty());
  system.clipboard = LinkPayloadText(kLinkOfferTextPrefix, payload); // an offer where a reply is wanted
  ShellHostTestAccess::PinGatePaste(host);
  EXPECT_EQ(std::string(host.State().pin_gate.error.c_str()), Tr("pin.link_err_unreadable"));
  system.clipboard = "Here it is: " + LinkPayloadText(kLinkReplyTextPrefix, payload) + "\nthanks";
  ShellHostTestAccess::PinGatePaste(host);
  EXPECT_TRUE(host.State().pin_gate.error.empty());
  EXPECT_TRUE(host.State().pin_gate.payload_hidden) << "kept for Continue";
  ASSERT_EQ(host.State().toasts.size(), 1u) << "a pasted reply is said on the pill, once";
  EXPECT_EQ(std::string(host.State().toasts.front().message.c_str()), Tr("pin.link_pasted"));
  ShellHostTestAccess::PinGateClearPayload(host);
  ui::SetSystemInterface(nullptr);
}

} // namespace pbr
