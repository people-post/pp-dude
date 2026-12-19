#pragma once

#include "view/ShellInterruption.h"
#include "view/ShellLayout.h"
#include "view/ShellTypes.h"
#include "view/ViewSystem.h"

#include <functional>
#include <string>
#include <string_view>
#include "view/types/Names.h"

namespace pp::dude::view {

/** Read-only shell chrome fields settings (and other surfaces) need without ShellHost. */
struct ShellChromeSnapshot {
  ColumnLayout column_layout = ColumnLayout::Split;
  NavTab nav_tab = NavTab::Home;
  /** Top transient pane is `settings_detail`. */
  bool settings_detail_transient = false;
  /** The wide column shows the settings section. */
  bool settings_detail_primary = false;
  /** Top transient pane is `contact_detail`. */
  bool contact_detail_transient = false;
  /** The shown stack's top pushed page's view key ("" none). */
  std::string top_page_key;
  /** The wide column shows a person's page. */
  bool contact_detail_primary = false;
  /** The wide layout's detail column: the view it shows (ShellLayout::ColumnKey); "" on the phone. */
  std::string primary_pane_key;
  NavBadgeState nav_badges{};
  std::string banner_message;
  bool auxiliary_open = false;
  /** Compact layout: the chat page is open over the list (false = the list or another page shows). */
  bool compact_chat_open = false;
  /** A ring or a call screen (any mode, the minimised chip too) is up. */
  bool call_shown = false;
  /** A call is on (answered or placed): its screen or bar sits in the call chrome, below the full-screen layers. */
  bool call_in_progress = false;
  /** The chats an incoming call rings for / a call in progress belongs to ("" none), and the call's running time as the
   *  in-call card shows it: the Chats list marks those rows (SessionCallRows.h). Read-only, never logged. */
  std::string call_ring_thread;
  bool call_ring_video = false;
  std::string call_thread;
  std::string call_elapsed;
  /** Wide layout: the call's picture fills the window over everything, so the open chat is not on screen. */
  bool call_picture_covers_chat = false;
  /** The call still rings the other side ("Calling…"). */
  bool call_calling = false;
  /**
   * Something is over the chat (or, on a phone, Settings shows while a chat waits on another tab): a dialog, a pushed
   * page, a sheet, the PIN gate, a ring, a call's page. Read-only; the chat's own page and a minimised call chip are not it.
   * Files are not taken into the chat while it is true (AttachState::layer_above).
   */
  bool layer_over_chat = false;

  // What the layout shows, for features that must not ask which layout it is (projects/adaptive-layout AL006).
  /** The open chat shows: it is its column's top (the phone's chat page over the list, the wide chat column) and the
   *  call's picture does not fill the window over it. Layers over it are `layer_over_chat`. */
  bool chat_shows = false;
  /** There is room beside the chat for its side panel (ask AI); without it the panel is a sheet. */
  bool side_panel_fits = false;
  /** Home shows its widgets (the brief, New messages); without them Home is the centred composer. */
  bool home_shows_widgets = false;
  /** The tabs include Contacts; without it the contacts list is a page pushed on the shown stack. */
  bool contacts_tab = false;
  /** A phone or a tablet: a choice opens as a page or a card, where a computer shows a small menu (one flow per
   *  platform, whatever the layout: adaptive-layout DESIGN § 5). */
  bool touch_platform = false;

  bool TabShown(const NavTab tab) const { return tab != NavTab::Contacts || contacts_tab; }
  /** The page `key` is open on the shown tab: on top of its stack or in its column. */
  bool PageShows(const std::string_view key) const { return top_page_key == key || primary_pane_key == key; }
};

/**
 * A send from the AI page's own composer (the PP 助手 list, no conversation open over it) starts a new AI
 * conversation; once one is open over that page, the same tab sends into it (text and pictures alike).
 */
/**
 * The wide layout's AI tab with a conversation open in the right column, beside the AI list (there is no phone-style
 * overlay: `compact_chat_open` is never set there; the open conversation is the primary pane "chat").
 */
inline bool AiConversationOpenBesideList(const ShellChromeSnapshot& chrome) {
  return chrome.column_layout == ColumnLayout::Split && chrome.nav_tab == NavTab::Home &&
         chrome.primary_pane_key == "chat";
}

inline bool SendStartsHomeConversation(const ShellChromeSnapshot& chrome) {
  return chrome.nav_tab == NavTab::Home && !chrome.compact_chat_open && !AiConversationOpenBesideList(chrome);
}

inline ShellChromeSnapshot ProjectShellChromeSnapshot(const ShellState& state) {
  ShellChromeSnapshot snap;
  snap.column_layout = state.column_layout;
  snap.nav_tab = state.nav_tab;
  snap.touch_platform = ViewOnMobile();
  const PaneState* top_page = ShellLayout::Stack(state).TopPage();
  snap.settings_detail_transient = top_page && top_page->spec.key == "settings_detail";
  const bool wide = state.column_layout != ColumnLayout::Stacked;
  snap.primary_pane_key = wide ? ShellLayout::ColumnKey(state) : std::string();
  snap.settings_detail_primary = snap.primary_pane_key == "settings_detail";
  snap.contact_detail_transient = top_page && top_page->spec.key == "contact_detail";
  snap.top_page_key = top_page ? top_page->spec.key : std::string();
  snap.contact_detail_primary = snap.primary_pane_key == "contact_detail";
  snap.nav_badges = state.nav_badges;
  snap.banner_message = state.banner_message.c_str();
  snap.auxiliary_open = state.auxiliary_open;
  snap.compact_chat_open = ShellLayout::ChatOpen(state);
  snap.call_shown = state.call_ring.active || state.call_in_progress.active;
  snap.call_in_progress = state.call_in_progress.active;
  snap.call_picture_covers_chat = state.column_layout != ColumnLayout::Stacked && state.call_in_progress.active &&
                                  !state.call_in_progress.failed_kept && state.call_picture == CallPicture::FillWindow;
  if (state.call_ring.active) {
    snap.call_ring_thread = state.call_ring.thread_id.c_str();
    snap.call_ring_video = state.call_ring.video_allowed;
  }
  // The "Couldn't connect" page kept with no call behind it marks no chat (review item 5).
  if (state.call_in_progress.active && !state.call_in_progress.failed_kept) {
    snap.call_thread = state.call_in_progress.thread_id.c_str();
    snap.call_elapsed = state.call_in_progress.elapsed.c_str();
    snap.call_calling = state.call_in_progress.calling;
  }
  InterruptionKind top = ShellInterruption::Top(state);
  if (top == InterruptionKind::LiveSessionOn && state.call_in_progress.mode == CallChromeMode::Minimized) {
    // Only the chip: what is over the chat is whatever the call was hiding in the order of layers.
    ShellState without_call = state;
    without_call.call_in_progress.active = false;
    top = ShellInterruption::Top(without_call);
  }
  // Phones on Settings: the chat model may hold a chat kept on another tab's stack, which is not on screen.
  snap.layer_over_chat = (top != InterruptionKind::None && top != InterruptionKind::CompactChatOverlay) ||
                         (state.column_layout == ColumnLayout::Stacked && state.nav_tab == NavTab::Me);
  const bool compact = state.column_layout == ColumnLayout::Stacked;
  snap.chat_shows =
      compact ? snap.compact_chat_open : snap.primary_pane_key == "chat" && !snap.call_picture_covers_chat;
  snap.side_panel_fits = !compact;
  snap.home_shows_widgets = compact;
  snap.contacts_tab = ShellLayout::ContactsTabShown(state);
  return snap;
}

/**
 * Shell navigation / layout ports for settings and other UI surfaces.
 * Declared here (consumer); Application fills from ShellHost. Not a singleton.
 */
struct ShellNavigationPorts {
  std::function<ShellChromeSnapshot()> snapshot;

  // Routes (projects/adaptive-layout AL006): a feature says where it goes; the shell shows it the way the layout does.
  /**
   * Opens chat `thread_id` on `tab`'s stack: the tab shows, its stack goes back to its list and the chat opens over
   * it (the phone's chat page, the wide chat column). Settings and Contacts hold no chats: there it opens on Chats.
   * Call it before the chat model takes the thread: a tab change tells the tab's owner first.
   */
  std::function<void(const std::string& thread_id, NavTab tab)> open_chat;
  /**
   * A pick in a list (a contact's row, a settings entry's page): its page shows over the list or beside it, in place
   * of the one an earlier pick showed. Returns its id: has_transient, close_transient and the popped notice work on it.
   */
  std::function<int(const PaneSpec& spec)> show_page;
  /** A page pushed over what shows (a button in a page); returns its id. */
  std::function<int(const PaneSpec& spec)> push_page;
  /** The contacts list: its tab where the tabs have one, else its page pushed on the shown stack. Returns the pushed
   *  page's id; 0 when nothing was pushed (the tab, or the list already on top). */
  std::function<int()> open_contacts;

  std::function<void(const std::string& id)> clear_local_back;
  std::function<void(const std::string& id, std::function<void()> commit)> push_local_back;
  std::function<bool(const std::string& id)> has_local_back;
  /** Settings (phone): a secret page is open over a section, so the tab bar is off (ShellHost::SetSecretPageOpen). */
  std::function<void(bool open)> set_secret_page_open;

  std::function<void(NavTab tab)> select_nav_tab;
  /** Something is about to open on `tab` (a chat, a settings section): shown at its first page (ShellHost::SelectNavTabToOpen). */
  std::function<void(NavTab tab)> select_nav_tab_to_open;
  /** A page pushed over what shows (ShellHost::PushTransient); returns its id. */
  std::function<int(const PaneSpec& spec)> push_transient;
  std::function<void()> pop_transient;
  /** Pushed page `page_id` is still on a tab's stack (popped by its back, a swipe or code otherwise). */
  std::function<bool(int page_id)> has_transient;
  /** Pushed page `page_id` is on the shown tab's stack (another tab keeps it while that tab is left). */
  std::function<bool(int page_id)> transient_on_shown_stack;
  /** Pops pushed page `page_id` and the pages over it (ShellHost::CloseTransient). */
  std::function<void(int page_id)> close_transient;
  /** Pops every pushed page of the shown stack (leaving for a chat from a page pushed over another chat). */
  std::function<void()> pop_all_transients;
  /** The shown stack's chat goes: its list shows (ShellHost::CloseChat). */
  std::function<void()> close_chat;
  /** Instant dismiss (Escape / local-back commit). Returns true when consumed. */
  std::function<bool()> request_dismiss_instant;
  std::function<void()> refresh_dismiss_gestures;
  std::function<void()> request_remount_nav_rail;
  std::function<void(bool visible, const ui::String& message)> set_activity;
  std::function<void(bool restore_focus_after, const char* reason)> request_sync_layout;
  /** Bootstrap / deferred font load — UI-owned chrome readiness flag (apply / read-only). */
  std::function<void(bool)> set_fonts_ready;
  std::function<bool()> fonts_ready;
  /** After deferred unlock decision — drop first-paint arm on the brand cover. */
  std::function<void()> settle_startup_cover;
  std::function<void(const NavBadgeState& badges)> set_nav_badges;
  std::function<void(bool available)> set_auxiliary_available;
  std::function<void()> open_auxiliary;
  std::function<void()> close_auxiliary;
  /** The wide chat's ask-AI side panel (ShellHost::OpenAskSide); `changed` runs after it opens or closes, by any path. */
  /** True when it opened (the wide layout, a chat shown). */
  std::function<bool()> open_ask_side;
  std::function<void(bool by_user)> close_ask_side;
  std::function<void(std::function<void(bool open)> changed)> set_on_ask_side_changed;
  std::function<int(const PaneSpec& spec)> push_layer;
  std::function<void(int layer_id)> close_layer;
  /** The layer push_layer returned is still open (a sheet stacked over others learns it was closed). */
  std::function<bool(int layer_id)> has_layer;
  /** `closed` runs once when layer `layer_id` is gone, by any path (X, scrim, swipe, tab switch, a tapped chat's
   *  clear-out, code); not when the layer was already gone. Lets an owner tie a resource to the layer's lifetime. */
  std::function<void(int layer_id, std::function<void()> closed)> watch_layer_closed;
  /** Closes every page sheet at once (a button in a sheet stacked over others leaves for another page). */
  std::function<void()> close_page_sheets;
  /** A notification tap opens its chat: what is over it goes (ShellHost::ClearForTappedChat). */
  std::function<void()> clear_for_tapped_chat;
  /** The tapped chat (or the chat list) is open: the tap's cover goes (ShellHost::ReleaseTapCover). */
  std::function<void()> release_tap_cover;
  /** The tap's cover is armed (ShellHost::TapCoverArmed); unset = never. */
  std::function<bool()> tap_cover_armed;
  /** The chat about to open is the tapped one (ShellHost::SetTappedChatOpening): its page does not slide in. */
  std::function<void(bool opening)> tapped_chat_opening;
  /**
   * Mobile / compact IME-replacement bottom panel (latch height, no scrim, remount-only).
   * set_bottom_chrome returns false when that presentation is unavailable (expanded desktop).
   */
  std::function<bool(const BottomChromeSpec& spec)> set_bottom_chrome;
  std::function<void()> clear_bottom_chrome;
  std::function<bool()> bottom_chrome_open;
  std::function<bool()> uses_bottom_chrome;
};

} // namespace pp::dude::view
