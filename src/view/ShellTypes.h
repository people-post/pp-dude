#pragma once

#include "view/CallChipDock.h"

#include <ui/base/Types.h>

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "view/types/Names.h"

namespace pp::dude::view {

/** This device's link to our service, as the Chats status line shows it (#175). */
enum class ChatsLink { Unknown, Offline, Connecting, Online };

enum class PaneRole { Primary, Secondary, Auxiliary, Transient };

/** How a tab's column shows its stack (projects/adaptive-layout AL003): split from 700dp (the first page beside the top
 *  one), stacked under it (one page at a time). */
enum class ColumnLayout { Stacked, Split };

enum class NavTab { Home, Sessions, Contacts, Me };
inline constexpr std::size_t kNavTabCount = 4;

enum class OverlayKind { Generic, Alert, Confirm, Custom };

/**
 * Where a phone page sheet stops (Kenneth 2026-11-04, every sheet alike): Large is the height it opens at (about 4/5
 * of the screen, a strip of the page behind left in sight); Full near the top of the screen; Half about half of it;
 * Small about a third (the title row and the top of the content).
 */
enum class SheetDetent { Full, Large, Half, Small };

enum class InterruptionKind {
  None,
  CompactChatOverlay,
  AuxiliarySheet,
  Transient,
  OverlayLayer,
  Dialog,
  CallRing,
  LiveSessionOn,
  PinGate,
};

/** Which chrome is frosted. Phones: the stack bar over the shown stack's pages (projects/nav-stacks NV001; its material
 *  shows once content is under it), the tab bar (BottomNav) and the auxiliary sheet's header. The Wide* surfaces are
 *  the wide layout's conversation column: its header strip (top) and its composer strip (bottom). */
enum class CompactChromeFrostSurface {
  None,
  StackBar,
  BottomNav,
  AuxiliarySheetChrome,
  WidePaneHeader,
  WideComposer,
};

/**
 * The frosted surfaces of one frame: at most one per bar position, so two blurs at most (a top bar and a bottom
 * bar). A page that frosts both its top and bottom bar declares both here; nothing else may blur.
 */
struct CompactChromeFrost {
  CompactChromeFrostSurface top = CompactChromeFrostSurface::None;
  CompactChromeFrostSurface bottom = CompactChromeFrostSurface::None;
};

enum class ToastDuration { Short, Long };

struct ShellConfig {
  float secondary_width_dp = 240.f;
  float auxiliary_width_dp = 320.f;
  float toolbar_height_dp = 48.f;
  /** Desktop custom title bar height (0 on mobile). */
  float titlebar_height_dp = 36.f;
  /** Desktop + expanded bottom status bar height. */
  float statusbar_height_dp = 24.f;
  /**
   * Window control cluster width for hit-test exclusion.
   * Win/Linux icon strip ~120dp; macOS traffic lights ~68dp (set in ShellHost).
   */
  float titlebar_controls_width_dp = 120.f;
  float frame_padding_dp = 24.f;
  /**
   * Compact bottom nav bar height (excludes safe-area inset): the band the floating tab capsule sits in, 56dp with 2dp
   * above and 8dp below (components.rcss .shell-nav-rail--capsule; its spacer .tab-bar-clear is this + 16dp).
   */
  float compact_nav_height_dp = 66.f;
  /** Horizontal inset for the compact tab bar (full-width, so 0). */
  float compact_nav_horizontal_inset_dp = 0.f;
  size_t max_toasts = 3;
  float toast_short_ms = 3000.f;
};

/** What paints along the bottom edge of the compact shell (decides who covers the home-indicator strip). */
enum class CompactBottomSurface {
  None,     ///< Desktop / nothing: the document body shrinks by the inset.
  TabBar,   ///< Tab bar shown: the bar grows by the inset and paints the strip.
  Composer, ///< Chat overlay (no tab bar): the composer mount pads by the inset and paints the strip.
  Page,     ///< Transient page: the page pads by the inset and paints the strip.
};

/** Derived dp offsets for compact floating chrome + safe-area (lg1). */
struct CompactChromeLayout {
  /**
   * Body top offset — kept at 0 so the document background paints under the
   * translucent status bar (edge-to-edge blend).
   */
  float shell_top_dp = 0.f;
  /** Bottom inset for the home indicator; applied to the shell document body. 0 while the keyboard is up, so the body
   *  (theme background) stays full-bleed and paints behind the keyboard — the keyboard inset lifts the content instead
   *  (content_bottom_inset_dp), the same edge-to-edge trick the top uses (content_top_dp under the status bar).
   *  Without that the window's clear colour (transparent black) shows through the keyboard's rounded top corners. */
  float shell_bottom_dp = 0.f;
  /** Keyboard inset applied to #shell-root (not the body) so content clears the on-screen keyboard while the body
   *  background still fills behind it. 0 when no keyboard is up. */
  float content_bottom_inset_dp = 0.f;
  /**
   * Top inset applied to #shell-root / chrome so content clears the status bar
   * (mobile) and/or the desktop custom title bar.
   */
  float content_top_dp = 0.f;
  /** Extra padding inside content so the last row clears the floating nav. */
  float content_padding_bottom_dp = 0.f;
  /** The on-screen keyboard is up over a tab-bar page: the tab bar is hidden (the keyboard covers it) so content is
   *  not squeezed above a floating bar. */
  bool tab_bar_hidden = false;
  float chrome_bottom_dp = 0.f;
  /**
   * Home-indicator inset the bottom surface (tab bar / composer mount / transient page) pads itself by
   * so its background reaches the screen edge. 0 while the keyboard is up or on desktop.
   */
  float bottom_surface_padding_dp = 0.f;
  /** Auxiliary sheet offset above the compact nav rail. */
  float sheet_bottom_dp = 0.f;
  float chrome_horizontal_inset_dp = 0.f;
  /**
   * Phone toast: distance of the toast stack from the bottom of the document body, so the pill sits just
   * above the tab bar / composer (and so above the keyboard). 0 when there is no bottom surface (desktop).
   */
  float toast_bottom_dp = 0.f;
};

struct PaneSpec {
  std::string key;
  std::string rml_path;
  PaneRole role = PaneRole::Primary;
  ui::String toolbar_label;
  bool provides_composer = false;
  /**
   * When non-empty, PushLayer stores this element id for RestoreFocus on close
   * instead of the live focus element (often the button that opened the overlay).
   */
  std::string return_focus_id;
  /**
   * PushLayer on phones: an iOS page sheet (rises from the bottom to SheetDetent::Large, rounded top, grab handle,
   * the page behind dimmed; dragged between small, half, large and full, let go low or flicked down from small to
   * close) instead of the centred
   * panel. Desktop is unchanged.
   */
  bool page_sheet = false;
  /**
   * PushLayer on phones: a full-screen page reaching every screen edge (under the status bar and the home indicator)
   * with no scrim, frame or close button: the view brings its own way out and keeps its controls inside the
   * shell-overlay-body, which ShellHost pads by the safe areas. Desktop is unchanged.
   */
  bool full_screen = false;
  /**
   * PushTransient on phones: the tab bar does not show over this page nor over anything pushed on it (projects/nav-stacks
   * NV008; a chat hides it too). Other pushed pages have the tab bar drawn over them, and end above it.
   */
  bool hides_tab_bar = false;
  /**
   * PushLayer on phones, a page sheet whose view draws its own bar with a Cancel at the left (a sheet with steps,
   * projects/nav-stacks § 4): the shell leaves out its close button. Desktop is unchanged.
   */
  bool own_bar = false;
  /** A phone page sheet's first stop (the reaction emoji picker opens at Small, about a third of the screen). */
  SheetDetent sheet_detent = SheetDetent::Large;
  /**
   * PushLayer on the desktop: a modal panel. The dimmed scrim covers the whole window (the status bar too, not just the
   * shell's content area), the panel is centred in the window, and the focus leaves what was under it. Phones and
   * layers that are page sheets are unchanged.
   */
  bool modal = false;
};

/** IME-replacement bottom panel (mobile/compact); not a modal overlay. It takes the on-screen keyboard's last height
 *  (ShellHost), like the keyboard it stands in for. */
struct BottomChromeSpec {
  std::string key;
  std::string rml_path;
};

struct PaneState {
  PaneSpec spec;
  int id = 0;
  /** Shown for a pick in a list (ShellHost::ShowPage): beside the list, it needs no back of its own. */
  bool picked = false;
};

/** What a tab's stack holds over the tab's own page (projects/nav-stacks DESIGN § 2). */
enum class NavEntryKind {
  /** The phone's chat over its tab's page (Chats, the AI page). Always the first entry: pages pushed before it was
   *  opened stay over it. */
  Chat,
  /** A page pushed over the tab (ShellHost::PushTransient). */
  Page,
  /** A settings section, or a page opened inside one, drawn by the view under it (settings.rml); popping it puts
   *  that view back (ShellHost::PushLocalBack). */
  Section,
};

struct NavEntry {
  NavEntryKind kind = NavEntryKind::Page;
  /** Chat: the thread it shows (its route: the chat model opens it again when the entry shows again). */
  std::string thread_id;
  /** Page: the pushed page. Its id is the route's key: the page's owner keeps what the page shows under it and shows it
   *  again when told (ShellHost::SetOnPageShown). */
  PaneState page;
  /** Section: its id (settings_detail, settings_subpage, …) and what puts the view under it back. */
  std::string section;
  std::function<void()> pop_section;
};

/**
 * One tab's stack: what is pushed over its page, bottom first. Back takes the top entry off, whatever its kind; the
 * page under a pushed page is the page entry under it, else the chat, else the tab's page. Only ShellHost changes it.
 */
class NavStack {
public:
  const std::vector<NavEntry>& Entries() const { return entries_; }
  bool Empty() const { return entries_.empty(); }
  const NavEntry* Top() const { return entries_.empty() ? nullptr : &entries_.back(); }
  bool HasChat() const;
  bool HasPages() const { return TopPage() != nullptr; }
  std::size_t PageCount() const;
  const PaneState* TopPage() const;
  /** The page the top page covers; null when the chat or the tab's page is under it. */
  const PaneState* PageUnderTopPage() const;
  bool HasPage(int id) const;
  bool HasSection(std::string_view id) const;
  /** The top entry when it is a section. */
  const NavEntry* TopSection() const;

  /** The chat's thread ("" with no chat). */
  std::string ChatThread() const;
  /** Puts the chat showing `thread_id` at the bottom, under any page (one already there now shows that thread); false
   *  when it was there already. */
  bool OpenChat(std::string thread_id = {});
  bool CloseChat();
  void PushPage(PaneState page);
  /** Takes entries `from` to the top off, bottom first (a layout change moves them to another tab's stack). */
  std::vector<NavEntry> Split(std::size_t from);
  /** Puts `entries` on top, bottom first. */
  void Append(std::vector<NavEntry> entries);
  /** Takes the top page off, with the sections opened inside it (they belong to its view). */
  std::optional<PaneState> PopPage();
  /** Pushes a section on top; one with this id already on the stack moves there. */
  void PushSection(std::string id, std::function<void()> pop);
  bool RemoveSection(std::string_view id);
  /** Takes the top entry off when it is a section. */
  std::optional<NavEntry> PopSection();
  /** Drops the sections, leaving the chat and the pages. */
  void DropSections();

private:
  std::vector<NavEntry> entries_;
};

struct OverlayEntry {
  int id = 0;
  OverlayKind kind = OverlayKind::Generic;
  /** ViewCatalog key (e.g. emoji_picker); used for presentation variants. */
  std::string key;
  std::string rml_path;
  std::function<void(bool)> on_result;
  /** PaneSpec::page_sheet: shown as a page sheet on phones. */
  bool page_sheet = false;
  /** Where the sheet stands now (moved by its drag); while the keyboard is up it shows full height anyway. */
  SheetDetent sheet_detent = SheetDetent::Large;
  /** PaneSpec::full_screen: edge to edge on phones. */
  bool full_screen = false;
  /** PaneSpec::own_bar: a phone page sheet with no close button of the shell's. */
  bool own_bar = false;
  /** PaneSpec::modal: the desktop panel that blocks the whole window. */
  bool modal = false;
};

struct ToastEntry {
  int id = 0;
  ui::String message;
  float expires_at_ms = 0.f;
};

struct DialogState {
  bool active = false;
  OverlayKind kind = OverlayKind::Alert;
  ui::String title;
  ui::String message;
  /** When non-empty, used as the primary button label instead of common.ok. */
  ui::String ok_label;
  /** When non-empty, used as the cancel button label instead of common.cancel. */
  ui::String cancel_label;
  bool show_cancel = false;
  /** The confirm button deletes / removes / resets something: shown in the danger colour on the phone. */
  bool destructive = false;
  bool show_checkbox = false;
  ui::String checkbox_label;
  bool checkbox_checked = false;
  bool show_prompt = false;
  ui::String prompt_value;
  /** A short line under the message with a "?" after it; the "?" opens `note_text` in the dialog ("" line: none). */
  ui::String note_line;
  ui::String note_text;
  bool note_open = false;
  /** A third, middle button (between cancel and the confirm button); empty: none. Cancel does not call `on_alt`. */
  ui::String alt_label;
  std::function<void(bool checkbox_checked)> on_alt;
  std::function<void(bool confirmed, bool checkbox_checked)> on_result;
  std::function<void(bool confirmed, std::string prompt_value)> on_prompt_result;
};

/** PIN unlock / create / chooser overlay. Unlock is mandatory; create and chooser may cancel. */
/** One cell of the recovery-phrase entry page: its number (1..24), its text and whether it is marked red. */
struct PhraseCellView {
  int n = 0;
  ui::String text;
  bool bad = false;
};

struct PinGateState {
  bool active = false;
  /** No vault yet: I'm new vs I already have an account. */
  bool identity_fork_mode = false;
  /**
   * The fork after "I already have an account" (DEV/DESIGN-register-later.md § 4): only the recovery phrase, linking
   * and Back (no "New account").
   */
  bool fork_restore_only = false;
  /** The fork over old data that cannot be opened (no vault, account files left): each choice resets first (§ 1). */
  bool fork_leftover = false;
  /** That fork's confirmation: the old data will be cleared — Continue / Cancel. */
  bool fork_confirm = false;
  bool chooser_mode = false;
  bool create_mode = false;
  /**
   * After choosing a PIN on this device: link it to the main device (M027) — this page shows the new device's offer,
   * then takes the main device's reply (scanned or pasted) — or, with `phrase_flow`, the recovery phrase.
   */
  bool link_paste_mode = false;
  /** The link page: the offer as a QR code (SVG content; "" none) and its 4 digits to compare. */
  ui::String link_offer_qr;
  ui::String link_offer_code;
  /** Small caption under the digits ("Valid for 15 minutes"). */
  ui::String link_valid;
  /** The code's side as CSS ("340dp"), set by the shell from the page it is drawn on (QrDisplay.h). */
  ui::String link_qr_side;
  /** The same offer as text, for "Copy as text" only: never bound to an element (it is over a kilobyte, B166). */
  ui::String link_offer_text;
  /** The link page's second screen (the main device's reply); false: the first (this device's code). */
  bool link_screen2 = false;
  /** The code ran out of time: neither it nor its digits are shown, only "Make a new one". */
  bool link_expired = false;
  /** The first screen's "Can't scan? Use text" was opened: "Copy as text" shows. */
  bool link_text_open = false;
  /** The link page can read the main device's reply with the camera. */
  bool link_can_scan = false;
  /** The paste page asks for a recovery phrase (multi-device M023) instead of a transfer code. */
  bool phrase_flow = false;
  /** The phrase page's 24 cells (empty on every other page). Bound to the cells' inputs. */
  std::vector<PhraseCellView> phrase_cells;
  /** One-shot requests the shell carries out when it takes this state (0-based cell; -1 none): focus it / scroll it into view. */
  int phrase_focus = -1;
  int phrase_scroll = -1;
  /** On the phrase page: the saved copy picked to restore from as well (its file name; empty: none). */
  ui::String saved_copy_name;
  /** Plain unlock (vault exists): shows the "Forgot PIN?" link; `forgot_open` expands its explanation. */
  bool unlock_mode = false;
  bool forgot_open = false;
  /** Unlock with a call waiting on a locked phone (PIN grace window): "unlock your phone" + "Enter PIN instead". */
  bool waiting_device_unlock = false;
  /** Settings asks for the PIN once (transfer code, recovery phrase) / changes it (old → new → again), B2. */
  bool verify_mode = false;
  bool change_mode = false;
  /** Field mode: the "confirm" field is out too (a new PIN: create, change's new-PIN step). */
  bool ask_confirm = false;
  /**
   * The app's own number pad instead of a field (phones only; a known digit PIN, or a new PIN). DEV/PLAN-pin-gate-
   * redesign.md B. `pin` / `pin_confirm` are never bound to an input then: the markup has none, no system keyboard.
   */
  bool keypad = false;
  /** The PIN is being checked (Argon2): keys, backspace and the links do nothing; the dots pulse. */
  bool keypad_busy = false;
  /** Dots drawn (unlock: the PIN's length; a new PIN: digits typed so far; its repeat: the first entry's length). */
  int keypad_slots = 0;
  int keypad_filled = 0;
  /** The bottom-left "OK" key (a new PIN's first entry with 4 or more digits). */
  bool keypad_ok_shown = false;
  /** The link under the pad to the field ("Use the keyboard" / "Use letters and numbers"). */
  ui::String keypad_text_label;
  /** Field mode: "Use the number pad" is offered (phones; a known digit PIN, or a new PIN). */
  bool keypad_offered = false;
  /**
   * Unlock with face / fingerprint unlock on (at-rest A014): the pad's bottom-left key (no "OK" is due there) and,
   * in field mode, a link prompt again. `biometric_kind` is `face`, `touch` or `fingerprint` (icon and words).
   */
  bool biometric_key = false;
  ui::String biometric_kind;
  /** One line about face / fingerprint unlock on the door ("" none): pin.biometric_reset_hint after it was lost. */
  ui::String biometric_hint;
  /**
   * Face / fingerprint unlock on: the door opens with only the sensor's key and an "Enter PIN" button (as the
   * phone's own lock screen); the pad / field come after that button, or once the biometric unlock is lost.
   */
  bool biometric_first = false;
  ui::String title;
  ui::String message;
  ui::String error;
  ui::String pin;
  ui::String pin_confirm;
  /** Bound to the paste textarea's data-value. MUST stay small: data-if only sets display:none, so a hidden textarea
   *  still receives this value and shaping a multi-KB string freezes the app (B166/B167). An over-long paste is kept
   *  out of here (empty) and in `link_payload_full` instead. */
  ui::String link_payload;
  /** B166/B167: the real pasted value when it is too big to render; never bound to a textarea. Submit reads this when
   *  `payload_hidden`. A typed or short-pasted recovery phrase uses `link_payload` and leaves this empty. */
  ui::String link_payload_full;
  bool payload_hidden = false;
  std::function<void(bool unlocked)> on_result;
};

/** Incoming call ring. */
struct CallRingState {
  bool active = false;
  bool pulse = false;
  /** Phone ring page for a tapped call alert whose invite has not arrived: "Incoming call, connecting…", the answer
   *  buttons dimmed and dead. The real ring overwrites it in place (`active` stays true). */
  bool awaiting_invite = false;
  /** A 1:1 caller with no known name and no photo: the silhouette avatar, "Stranger" as the name. */
  bool caller_unknown = false;
  /** True when Accept would end an existing local call. */
  bool conflict = false;
  /** P001: initiation offer > 0 — show waive / take-all actions. */
  bool show_pricing = false;
  /** Take-all enabled only when settlement rails exist. */
  bool accept_charge_enabled = false;
  ui::String call_id;
  /** The chat this ring belongs to (the caller's 1:1 chat, the group's chat); empty: the device has none (a guest in a
   *  group it has no chat for). Answering opens it; never bound. */
  ui::String thread_id;
  ui::String caller_label;
  ui::String media_label;
  /** True when initiator allowed video for this session (V035). */
  bool video_allowed = false;
  ui::String eyebrow;
  ui::String conflict_hint;
  /** V062 5: ringing in as a guest of a group's call: "Joining shows you to the N people in this call." ("": not). */
  ui::String guest_hint;
  ui::String accept_label;
  /** I2/M3: label for the video-ring "voice answer" button (free / end-and-accept wording). */
  ui::String voice_answer_label;
  ui::String decline_label;
  ui::String pricing_label;
  ui::String accept_charge_label;
  ui::String accept_charge_hint;
  /** Short label under the round accept/video circle button (WeChat-style ring redesign). */
  ui::String accept_short;
  /** Short label under the round voice-answer circle button. */
  ui::String voice_short;
  // Phone ring page (DESIGN-pp-ui 8.12, mockups 06-CallRing / 06-CallGroupRing): the caller (or the group) big, what
  // kind of call under it. Avatar fields are written into the markup (a change remounts).
  ui::String phone_title;
  ui::String phone_subtitle;
  bool group = false;
  bool has_avatar = false;
  ui::String avatar_src;
  ui::String avatar_letter = "?";
  int avatar_tone = 0;
  // The three lines before the answer (CallRingSteps), all bound: the first is always done, the second is done unless
  // `step2_current`, the third is plain until `step3_done`. Their words are decided by the presenter layer.
  ui::String step1;
  ui::String step2;
  ui::String step3;
  bool step2_current = false;
  bool step3_done = false;
  /** False on a short page that has to give the lines' room to the price / conflict / guest text (CallRingShowsSteps). */
  bool show_steps = true;
  // Our own avatar on the 1:1 page's left (the same source as CallInProgressState::self_*); bound, so an unlock that
  // makes the photo readable is a dirty.
  bool self_has_avatar = false;
  ui::String self_avatar_src;
  ui::String self_avatar_letter = "?";
  int self_avatar_tone = 0;
};

/** One line of the phone call's "how this call got through" sheet (CallConnectStory events, in words). */
struct CallStoryLine {
  std::string time;
  std::string text;
  /** Drawn in the secure colour (how it connected, the encryption, a closer way); else success green. */
  bool secure = false;

  bool operator==(const CallStoryLine&) const = default;
};

/** One row in the in-call participant roster strip. */
struct CallRosterParticipantState {
  ui::String name;
  /** Decimal publisher stream_id for Immersive peer tiles. */
  ui::String stream_id;
  /** Communicating identity (not bound in RML). */
  ui::String identity;
  bool audio_muted = false;
  bool video_enabled = false;
  bool is_local = false;
  bool has_remote_video = false;
  bool has_avatar = false;
  ui::String avatar_src;
  ui::String avatar_letter = "?";
  int avatar_tone = 0;
  /** No known name and no photo: the tile shows the silhouette (phone page). */
  bool avatar_unknown = false;
  /** Speaking now (CallActiveSpeaker::Speaking; we by our microphone): the phone page rings the tile. Bound, and
   * part-dirtied on its own (CallChromeChangedVariables), at most every CallController::kSpeakingRingRefreshMs. */
  bool speaking = false;
  /** V060: the OS has their call audio (a phone call, Siri): the tile reads "On hold", dimmed. */
  bool on_hold = false;
  /** V060: their camera is off because their app is in the background: the tile reads "Camera paused". */
  bool video_paused = false;
  /** V067: nothing has come from them for a few seconds: the tile reads "Reconnecting…", dimmed, no live picture. */
  bool reconnecting = false;
  /**
   * MC004 4: still in the call, but nothing has come from them for the gone window (this device's path lost them; the
   * call keeps them): the tile reads "Can't hear" in place of "Reconnecting…", dimmed as reconnecting.
   */
  bool cant_hear = false;
  /** Only this device's own row: the camera is wanted but not on yet (waiting its turn, or resting in the background):
   * the tile reads "Restoring video…" (B225). */
  bool camera_resuming = false;
  /**
   * MC002 7: the tile's membership label — "Guest of Bob" ("Your guest"), or "Unverified" for one this device's copy of
   * the group's list does not have yet. Empty for a member.
   */
  ui::String membership_label;
};

/**
 * V062: a guest of the group's call this device may do something about, as the call chrome lists them (written into
 * the markup: a change remounts); MC002 7: an Unverified one too. `identity` is an account id (markup-safe).
 */
struct CallGuestActionState {
  ui::String identity;
  /** "Erin · Bob's guest", "Erin · Unverified". */
  ui::String line;
  /** "Add Erin to the group" (empty: not offered). */
  ui::String add_to_group_label;
  bool can_remove = false;

  bool operator==(const CallGuestActionState&) const = default;
};

/** In-call chrome presentation mode (V031). */
enum class CallChromeMode {
  Expanded = 0,
  Minimized = 1,
  Immersive = 2,
};

inline const char* CallChromeModeName(CallChromeMode mode) {
  switch (mode) {
    case CallChromeMode::Minimized:
      return "minimized";
    case CallChromeMode::Immersive:
      return "immersive";
    case CallChromeMode::Expanded:
    default:
      return "expanded";
  }
}

/**
 * Wide layout: how big the call's picture is. It lives in the call's own chat, two
 * thirds of the chat column by default; collapsed to the in-call card alone; filling the chat column (the transcript and
 * the composer go); or filling the window. Kept by ShellHost, back to TwoThirds with each new call.
 */
enum class CallPicture {
  TwoThirds = 0,
  Collapsed = 1,
  FillColumn = 2,
  FillWindow = 3,
};

/**
 * The call's audio output control: none (the device has one output), the speaker toggle (the built-in earpiece and
 * loudspeaker only), or the Audio menu (a headset, Bluetooth or another output is there too).
 */
enum class CallOutputControl { None, Toggle, Menu };

/** One output in the Audio menu: its kind (earpiece, speaker, wired, bluetooth, other) and whether the call is heard there. */
struct CallOutputEntry {
  std::string kind;
  bool current = false;
  bool operator==(const CallOutputEntry&) const = default;
};

/** Active in-call chrome. */
struct CallInProgressState {
  bool active = false;
  /** The chat this call belongs to (the 1:1 chat, the group's chat); empty: the device has none (a guest in a group it
   *  has no chat for). Wide layout: the call's picture lives in that chat and a click on the card opens it. Never bound. */
  ui::String thread_id;
  /** Wide layout's in-call card: its one status line, the plain sentence under it and
   *  whether its avatar is dimmed (the call waits: on hold, reconnecting). Decided by CallCardLine; bound. */
  ui::String card_status;
  ui::String card_note;
  bool card_dim = false;
  /** The taller card before connect (mockup call-desktop-2026-12-02, "接通中"): its three rows of the connection story
   *  and which of them is current (0..2; 3 once all three are done). Decided by CallCardSteps; bound. */
  ui::String card_step1;
  ui::String card_step2;
  ui::String card_step3;
  int card_step_current = 0;
  /** V060: this call is on hold, here or on the other side (the 1:1 page shows an "On hold" pill; the line says whose). */
  bool on_hold = false;
  /** V067, 1:1: the peer went quiet while the link is up (CallMediaDecision::peer_reconnecting): the page shows the
   *  group tile's "Reconnecting…" pill under their name. Bound. */
  bool peer_reconnecting = false;
  bool muted = false;
  bool camera_on = false;
  /** 1:1: the camera is wanted but not on yet (waiting its turn / resting after the background): the pip says so. */
  bool camera_resuming = false;
  /** The camera is on but the network holds our video back (CallMediaDecision::video_send_paused): the desktop picture
   * says the others can't see us for now. */
  bool video_paused = false;
  /** The camera on is the front one: the flip button is lit (#83). */
  bool camera_front = false;
  /** The call is heard on the loudspeaker (CallSpeakerView::on). UI: same icon, contrast encodes status. */
  bool speaker_on = false;
  /** The speaker choice did not take: chosen and heard differ (CallSpeakerView::pending). Bound. */
  bool speaker_pending = false;
  /** The speaker button's label: Speaker, the headset heard instead, or "Not switched" (CallSpeakerView). Bound. */
  ui::String speaker_label;
  bool stage_visible = false;
  bool remote_video = false;
  bool local_preview = false;
  /** True when joined count > 2 or call started from a group thread. */
  bool show_roster = false;
  /** Mid-call invite affordance. */
  bool show_invite = false;
  /** G022: "Make a group…" (a call with no group and 3+ in it). */
  bool show_make_group = false;
  /** G022: the banner of a group someone here made with everyone ("" = none); Join / Not now under it. */
  ui::String group_invite_text;
  /** V062: the guests this device may remove or invite to the group (owner / admins; whoever may invite). */
  std::vector<CallGuestActionState> guest_actions;
  /** Show Retry after 1:1 P2P connect fail/timeout. */
  bool show_retry = false;
  /** An outgoing call still ringing: the phone shows a labelled Cancel (ShowsCancelCall). */
  bool calling = false;
  /** Phone-like devices: earpiece / speakerphone toggle. */
  bool show_speaker = false;
  /** Which output control shows (CallOutputControlFor); `outputs` lists the Audio menu's entries, the OS's order. */
  CallOutputControl output_control = CallOutputControl::None;
  std::vector<CallOutputEntry> outputs;
  /** The call's mic has picked up no sound for a while, unmuted and not on hold (CallMediaDecision::mic_silent). */
  bool mic_silent = false;
  /** Hide Camera when video disallowed, encoder missing, or hop A↑ too small for video_lo. */
  bool show_camera = true;
  /** Phones with the camera on: switch front / rear camera. */
  bool show_flip = false;
  /** Expanded (top bar), Immersive (people grid), or Minimized (corner chip). */
  CallChromeMode mode = CallChromeMode::Expanded;
  /**
   * #166: where the minimised chip rests after a drag (CallChipDock): 0 never dragged this call (the default top-right
   * corner class), 1 left side, 2 right side; and its height in the band, 0 (top) .. 1000 (bottom), ignored for 0.
   * Applied when mode == Minimized; reset with each call (CallController).
   */
  int minimized_side = 0;
  int minimized_y_permille = 0;
  /** #189: the minimised chip is the small handle hanging on its side's edge (kSide* 1/2 only), not the full bar. */
  bool minimized_tucked = false;
  int participant_count = 0;
  /** Either side's camera is on or coming (CallHasVideo), set by ShellHost on each apply and bound (the wide card's
   *  Show video key and status icon): a camera coming on needs no remount. */
  bool has_video = false;
  /**
   * The wide layout's group tiles, set by ShellHost from the roster: the columns, and how
   * many rows share the area's height (more rows scroll). Bound; see CallGridShapeFor.
   */
  int grid_cols = 2;
  int grid_rows_fit = 2;
  std::vector<CallRosterParticipantState> roster;
  /** Immersive's spotlit roster row (its stream_id; empty: the grid) — V059, CallSpotlight.h. */
  ui::String spotlight_stream;
  /** The spotlit tile covers the area, cropped (else the whole frame, letterboxed). Double-tap toggles. */
  bool spotlight_fill = true;
  /** The desktop's peer tiles: the user has not chosen fill / fit, so each frame's shape decides (fit="auto"). */
  bool spotlight_fit_auto = true;
  /** With a spotlight: its row, and everyone else's for the strip (copies of roster rows). */
  std::vector<CallRosterParticipantState> spotlight_rows;
  std::vector<CallRosterParticipantState> strip_rows;
  ui::String call_id;
  ui::String title;
  ui::String subtitle;
  /** A warning triangle before the subtitle (the call audio is broken). Bound. */
  bool subtitle_warning = false;
  /** Secondary tip under subtitle (Local Network / mic / firewall). */
  ui::String status_hint;
  ui::String elapsed;
  ui::String peer_label;
  /** Quantized mic level 0..5 for speaking meter bars. */
  int mic_level = 0;
  /** Quantized remote audio level 0..5. */
  int peer_level = 0;
  ui::String mic_hint;
  ui::String peer_hint;
  ui::String remote_placeholder;
  /** Bound mode name for data-model / tests (`expanded` / `minimized` / `immersive`). */
  ui::String mode_str = "expanded";
  /**
   * Path quality bars 0..4 (statusbar reach language). Label omitted when good
   * (`quality_label` empty); Fair/Poor/NoAudio set a short status string.
   */
  int quality_bars = 4;
  bool quality_ok = true;
  bool quality_warn = false;
  bool quality_error = false;
  ui::String quality_label;
  ui::String quality_hint;
  /** Debug-only subtitle under elapsed (`SFU · 24k · …`). */
  bool show_debug_subtitle = false;
  ui::String debug_subtitle;

  // --- Phone call page (DESIGN-pp-ui 8.12 with its 2026-11-04 connection story; mockups 06-Call*, 08). Fields
  // written into the markup remount when they change (CallChromeSync); the bound ones dirty only themselves.
  /** The other person's name (1:1) or the group's name. */
  ui::String phone_title;
  bool video = false;
  bool peer_has_avatar = false;
  ui::String peer_avatar_src;
  ui::String peer_avatar_letter = "?";
  int peer_avatar_tone = 0;
  /** The 1:1 peer has no known name and no photo: the silhouette instead of a letter. */
  bool peer_unknown = false;
  bool self_has_avatar = false;
  ui::String self_avatar_src;
  ui::String self_avatar_letter = "?";
  int self_avatar_tone = 0;
  /** Couldn't connect / disconnected: the failure page (plain words, Try again / Close). */
  bool phone_failed = false;
  ui::String failed_text;
  /** A 1:1 call that could not connect (OffersRedial): Call again / Try later, and the bar's retry icon calls again. */
  bool offer_redial = false;
  /**
   * DEV/PLAN-call-failed-redial.md 6: the failure page kept with no call behind it (the other side ended a call that
   * never connected): full page only (never the chip), nothing to mute, no live frames.
   */
  bool failed_kept = false;
  /** Before connect: the moving line, the steps (0: calling, 1: answered) and the rotating tips (RCSS only). */
  bool story_active = false;
  int story_stage = 0;
  ui::String story_step1;
  ui::String story_step2;
  ui::String story_step3;
  ui::String story_step4;
  ui::String story_step5;
  /** How many of the step lines show: 3 (group), 4 (this device answered), 5 (this device called; #172). */
  int story_step_count = 3;
  /** This device is the callee (answered): the spark runs from them towards us. Written into the markup. */
  bool story_inbound = false;
  /** 1:1 answerer: the done lines the ring page showed (received, on the network, who), above the steps. Empty: none. */
  std::vector<std::string> story_lead;
  /** The answering list's scroll, bound as styles (a stage advance is a dirty, not a remount): the list's margin-top
   *  ("-68dp" when moved up, else "0dp") and the clip's height (exactly the rows that fit when moved up, else "auto"). */
  ui::String story_offset = "0dp";
  ui::String story_clip = "auto";
  /** Just connected (1:1): "Connected directly, 0.9 s" for 4 s, then it fades (bound). */
  ui::String result_text;
  bool result_fading = false;
  /** In call: PP's own signal bar, two dots joined by a line and four bars (bound; changes at most every 500 ms). */
  bool signal_shown = false;
  int signal_bars = 4;
  /** 0 good (secure), 1 fair (warn + word), 2 poor (danger + word). */
  int signal_tone = 0;
  ui::String signal_word;
  /** The top pill (DESIGN-pp-ui 8.11): slower line, reconnecting, closer way (bound). */
  ui::String notice_text;
  bool notice_fading = false;
  /** The reconnect capsule above the button bar (#171; empty text: hidden). Bound. */
  ui::String reconnect_text;
  bool reconnect_ok = false;
  bool reconnect_fading = false;
  /** The call timer greys while the line is down. */
  bool reconnect_dim = false;
  /** The "how this call got through" sheet (a tap on the signal bar). */
  bool story_sheet_open = false;
  std::vector<CallStoryLine> story_lines;
  ui::String story_how;
};

struct PaneVisibility {
  bool secondary = false;
  bool primary = true;
  bool auxiliary = false;
  bool compact_nav_page = false;
  bool compact_chat_overlay = false;
  bool auxiliary_sheet = false;
};

struct NavBadgeState {
  int sessions_unread = 0;
  /** Reserved for contacts-tab queues (intro requests, pending invites). Not chat unread; always 0 until those exist. */
  int contacts_unread = 0;
  ui::String sessions_unread_display;
  ui::String contacts_unread_display;
  /** Wide layout: a ring or a call is up and another tab than Chats shows, so the
   *  Chats icon wears a green dot. Set by ShellHost alone (RefreshCallIndicators); BadgeAggregator's copies leave it. */
  bool sessions_call = false;
};

struct ShellState {
  /** A desktop computer (Platform::IsDesktop; an iPad is not, even full screen, and a narrow desktop window is). Set by
   *  ShellHost; the link pages use it to put Paste before Scan (a computer's camera cannot read a phone screen). */
  bool desktop_computer = false;
  /** The new device's link page on a desktop computer: the window is wide enough for the code beside the steps
   *  (QrDisplay.h LinkComputerLayoutFor; ShellHost refreshes it when the window is resized). */
  bool link_two_columns = false;
  /** The window has the tab rail; the capsule without (ShellLayout::ApplyWindowWidth, AL001). */
  bool rail = true;
  /** The column's presentation (AL003). */
  ColumnLayout column_layout = ColumnLayout::Split;
  ui::String column_layout_str = "split";
  NavTab nav_tab = NavTab::Home;
  ui::String nav_tab_str = "home";
  /** Phone Settings: a secret page is pushed over a section (Security > Move to a new device). It keeps the tab bar
   *  off (SettingsController sets it through the navigation ports). */
  bool secret_page_open = false;
  std::vector<PaneState> panes;
  /**
   * Each tab's stack, indexed by NavTab (ShellLayout::Stack): the phone's chat, the pages pushed over the tab and the
   * settings sections, in the order they were opened. Phones keep each tab's (projects/nav-stacks NV002); the wide
   * layout has only the shown tab's pushed pages. Contacts is no phone tab: its page is pushed on the shown stack.
   */
  std::array<NavStack, kNavTabCount> nav_stacks;
  std::vector<OverlayEntry> overlay_stack;

  /** Phone Home: the AI conversation list slides in from the left (open_ai_drawer / close_ai_drawer). */
  bool ai_drawer_open = false;
  bool auxiliary_open = false;
  bool auxiliary_available = false;
  /**
   * Expanded layout, the open chat: the ask-AI side panel (the wide presentation of the phone's ask-AI sheet,
   * DEV/DESIGN-desktop-ui.md step 3) is shown; `ask_side_drawer` says it overlays the conversation instead of sitting
   * beside it (ShellLayout::AskSideMode). Not bound to the window model: the shell sets classes on its slot directly.
   */
  bool ask_side_open = false;
  bool ask_side_drawer = false;

  /** Expanded layout only: secondary pane width (dp, clamped by ShellLayout) and user collapse. */
  int sidebar_width_dp = 320;
  bool sidebar_collapsed = false;
  /** Phone layout: the active root page (Chats / Contacts / Me) has scrolled its 52dp large title away. */
  bool large_title_collapsed = false;
  /** Phone stack bar (projects/nav-stacks NV001, NV003): its chevron shows while the shown stack has an entry over its
   *  first page (ShellHost::SyncStackBar). */
  bool stack_back_shown = false;
  /** The stack bar is over a tab's first page: its title shows only once the large title has scrolled away. */
  bool stack_first_page = false;
  /** Phone stack bar: the top entry's title, and the title of the entry under it, which a pop or a swipe back fades in
   *  as the top one fades out (projects/nav-stacks NV004). Empty: none (a chat, a tab's first page). */
  ui::String stack_title;
  ui::String stack_title_under;
  /** Phone Chats header status line (this device's link to our service): "ok", "receiving", "connecting", "offline", or empty = unknown, nothing shown.
   * Set by event only (ShellHost::SetChatsLink); chats_link_text is the translated label. */
  ui::String chats_link_state;
  ui::String chats_link_text;
  /** The chat list shows its "Receiving messages…" pill (ShellHost::SetChatsReceiving): asked for and the link is "ok";
   * a connecting / offline line wins (the ask is kept and shows again once online). chats_link_state is "receiving" meanwhile. */
  bool chats_receiving = false;
  /** Expanded layout only: auxiliary pane width (dp, clamped by ShellLayout). */
  int auxiliary_width_dp = 320;

  ui::String banner_message;
  /** Files are being dragged over the chat: the overlay on the chat pane says what dropping would do (ShellHost::SetDropHint). */
  bool drop_hint_visible = false;
  ui::String drop_hint_text;
  /** True: dropping would send (the hint says "drop to send to <name>"); false: a refusal's line, `drop_hint_text` alone. */
  bool drop_hint_can = false;
  /** The sentence of the "can drop" state cut at the name, so the name is set in its own weight in any language. */
  ui::String drop_hint_prefix;
  ui::String drop_hint_name;
  ui::String drop_hint_suffix;
  /** The desktop title strip's text (WindowTitleFor): the product name, and the account's nickname once it has one. */
  ui::String window_title;
  /** Banners go away on their own (ShellFeedback::kBannerTtlMs); 0 = none showing. */
  float banner_expires_at_ms = 0.f;
  std::vector<ToastEntry> toasts;
  DialogState dialog;
  PinGateState pin_gate;
  CallRingState call_ring;
  CallInProgressState call_in_progress;
  /** Wide layout: the call picture's size (CallPicture); ShellHost sets it back to TwoThirds for each new call. */
  CallPicture call_picture = CallPicture::TwoThirds;
  /** Wide layout: the incoming-call card's answer and decline keys are dimmed and dead for a moment after the card
   *  first shows (ShellHost's ring tap guard), so a click aimed at the page under it cannot answer. Bound. */
  bool call_ring_locked = false;
  /** Wide layout: the call's End / Cancel / Leave are dimmed and dead for a moment after the in-call card replaced an
   *  answered ring's card in its place (End where Answer was), so a double-click on Answer cannot hang up. Bound. */
  bool call_end_locked = false;

  bool activity_visible = false;

  /**
   * Desktop + expanded bottom status bar (read-only ambient chrome).
   * Hidden on compact layout and on mobile/tablet platforms.
   * Left cluster: Brief · Direct · [divider · Help · Inbound] (+ sparse label). Right: activity.
   * See projects/network-status-chrome/.
   */
  bool statusbar_visible = false;
  bool statusbar_brief_visible = false;
  bool statusbar_brief_ok = false;
  bool statusbar_brief_failed = false;
  bool statusbar_brief_unknown = false;
  bool statusbar_direct_visible = false;
  bool statusbar_direct_ok = false;
  bool statusbar_direct_off = false;
  bool statusbar_direct_error = false;
  bool statusbar_direct_checking = false;
  bool statusbar_help_visible = false;
  bool statusbar_inbound_visible = false;
  bool statusbar_inbound_ok = false;
  bool statusbar_inbound_off = false;
  bool statusbar_load_circuit_visible = false;
  bool statusbar_load_media_visible = false;
  ui::String statusbar_load_circuit_label;
  ui::String statusbar_load_media_label;
  ui::String statusbar_load_circuit_title;
  ui::String statusbar_load_media_title;
  /** Sparse word for off/degraded states; empty when healthy. */
  ui::String statusbar_label;
  bool statusbar_label_warn = false;
  bool statusbar_label_error = false;
  /** Accessible names for icon-only slots (data-attr-title). */
  ui::String statusbar_brief_title;
  ui::String statusbar_direct_title;
  ui::String statusbar_help_title;
  ui::String statusbar_inbound_title;
  ui::String statusbar_cluster_title;
  /** Hybrid status popover (network-status-chrome s2). */
  bool statusbar_popover_open = false;
  /** The popover's "Open network settings" link: only while Advanced settings are shown (the rows live on that page). */
  bool statusbar_popover_advanced = false;
  ui::String statusbar_popover_brief_label;
  ui::String statusbar_popover_direct_label;
  ui::String statusbar_popover_reach_label;
  ui::String statusbar_popover_reach_summary;
  bool statusbar_popover_help_visible = false;
  ui::String statusbar_popover_help_label;
  bool statusbar_popover_upnp_visible = false;
  ui::String statusbar_popover_upnp_label;
  bool statusbar_popover_error_visible = false;
  ui::String statusbar_popover_error;
  bool statusbar_popover_load_visible = false;
  ui::String statusbar_popover_circuit_load;
  ui::String statusbar_popover_media_sessions;
  ui::String statusbar_popover_media_participants;
  bool statusbar_popover_network_visible = false;
  ui::String statusbar_popover_network_links;
  ui::String statusbar_popover_network_parked;
  ui::String statusbar_popover_network_rate;
  ui::String statusbar_popover_network_rtt;
  ui::String statusbar_popover_network_resend;
  ui::String statusbar_popover_relay_rate;

  NavBadgeState nav_badges;

  float shell_width_dp = 1280.f;
  /** The column's width: the window beside the rail (ShellLayout::ApplyWindowWidth). */
  float column_width_dp = 1280.f - 64.f;
  /**
   * #166: the dropped call chip's last top, the place it was for, and the layer / chip heights in dp (ShellHost, from
   * ShellCallChromeGesture and the laid-out elements; each kept until a newer one is known). The chip's markup puts a
   * rebuilt chip there (ShellCallChromeRml); 0: not known yet.
   */
  CallChipLayout call_chip_layout;
  /** Top safe-area inset in dp (SDL and/or machine prefs); clears status bar / notch. */
  int safe_area_top_dp = 0;
  /** Bottom safe-area inset in dp (SDL and/or machine prefs). */
  int safe_area_bottom_dp = 0;

  /**
   * Phone AI dot (DESIGN-pp-ui §8.14; ShellAiDot). From profile prefs: Me → AI assistant → Show AI dot and the
   * assistant look (`a` one eye, `b` two eyes, `c` cool, `d` plain), its size (`s` 52dp, `m` 64dp, `l` 76dp; bound),
   * and where it rests (side, height in the band).
   */
  bool ai_dot_enabled = true;
  ui::String ai_dot_look = "b";
  ui::String ai_dot_size = "m";
  bool ai_dot_left = false;
  int ai_dot_y_permille = 600;
  /** Tucked half off its side by the user (flung or dragged into the edge); kept with the place. */
  bool ai_dot_tucked = false;
  /** Bound: the dot is on screen now; its action now (AiDotModel::IdleName: `sway`, `blink`, `look`, `talk`, `shy`,
   * `wave`, `listen`, `think`, `five`, `happy`, `private`, `sleep`, `poke`, `pop`, or empty); asleep (eyes shut, still) after
   * its sleep until the next touch. */
  bool ai_dot_shown = false;
  ui::String ai_dot_idle;
  bool ai_dot_asleep = false;

  /** From profile prefs — opaque compact chrome only (no backdrop frost). */
  bool reduce_transparency = false;
  /** From profile prefs — when false, frost tier disabled; layout unchanged. */
  bool compact_chrome_frost = true;

  /** Desktop custom title bar (borderless window chrome). */
  bool titlebar_visible = false;
  /** macOS: drawn traffic lights on the leading edge. */
  bool titlebar_traffic_lights = false;
  bool window_maximized = false;
  /** Windows 11: the system rounds the window's corners (small radius); the 1dp outline follows them. */
  bool window_corners_small = false;

  /**
   * CJK/emoji fallback faces ready for chrome text. False until deferred load when the
   * UI language needs CJK; true immediately for Latin-only UI.
   */
  bool fonts_ready = true;
  /** Silent / deferred vault unlock in progress after first present. */
  bool unlock_in_progress = false;
  /**
   * Full-bleed brand cover until interactive-ready (silent unlock / messaging).
   * Hidden while the PIN gate needs input. Armed from first paint until deferred
   * unlock settles; then follows unlock_in_progress only.
   */
  bool startup_cover_visible = true;
};

} // namespace pp::dude::view
