#include "view/shell/ShellLayoutRml.h"

#include "view/ViewSystem.h"
#include "view/ShellInterruption.h"
#include "view/ShellLayout.h"

#include <sstream>
#include <utility>
#include "view/types/Names.h"

namespace pp::dude::view {

namespace {

/** A bar's material: a child element carrying the bar colour and, when this bar is a frosted surface (`frosted`:
 *  Transparency on too), the backdrop blur. The engine draws no backdrop blur on a bar that has a z-index and children
 *  itself, so the blur goes on this child. Put it first in the bar; its content is positioned above it. */
std::string BarMaterial(const bool frosted) {
  std::string out = "<div class=\"bar-material";
  if (frosted) {
    out += " bar-material--frost";
  }
  return out + "\"></div>";
}

/** The phone voice bubble's material, one switch: true = the real backdrop blur of the app's frosted bars (a childless
 *  material layer, `shell-chat-overlay--frost`); false = the 88% translucent approximation without a blur
 *  (`shell-chat-overlay--glass`). Transparency off is an opaque surface either way. The chat view's frame has the header's
 *  blur and the bubble's, two at most (the composer is a clear bar there). */
constexpr bool kVoiceBubbleBlur = true;

std::string SurfaceChromeClass(CompactChromeFrostSurface surface, CompactChromeFrostSurface active, bool frost_enabled,
                               bool solid) {
  std::string cls = "surface-chrome";
  if (frost_enabled && surface != CompactChromeFrostSurface::None && surface == active) {
    cls += " surface-chrome--frost";
  }
  if (solid) {
    cls += " surface-chrome--solid";
  }
  return cls;
}

} // namespace

std::string ShellLayoutRml::DropHintRml() {
  // Dropping would send: a soft ring inset in the pane, a round badge and "Drop to send to <name>" with the name in bold,
  // and the limit under it. Otherwise (a refusal): the same shape in grey, the refusal's own line, no limit.
  std::ostringstream out;
  out << "<div class=\"drop-hint\" id=\"drop-hint\" data-if=\"drop_hint_visible\" "
         "data-class-drop-hint--no=\"!drop_hint_can\">";
  out << "<div class=\"drop-hint-ring\" id=\"drop-hint-ring\"></div>";
  out << "<div class=\"drop-hint-stack\">";
  out << "<div class=\"drop-hint-badge\">"
         "<svg class=\"drop-hint-icon\" data-if=\"drop_hint_can\" src=\"../icons/v2/drop-tray.svg\" width=\"26\" "
         "height=\"26\"></svg>"
         "<svg class=\"drop-hint-icon\" data-if=\"!drop_hint_can\" src=\"../icons/v2/block.svg\" width=\"26\" "
         "height=\"26\"></svg></div>";
  out << "<div class=\"drop-hint-label\" data-if=\"drop_hint_can\"><span class=\"drop-hint-prefix\">"
         "{{drop_hint_prefix}}</span><span class=\"drop-hint-name\">{{drop_hint_name}}</span>"
         "<span class=\"drop-hint-suffix\">{{drop_hint_suffix}}</span></div>";
  out << "<div class=\"drop-hint-label drop-hint-label--no\" data-if=\"!drop_hint_can\">{{drop_hint_text}}</div>";
  out << "<div class=\"drop-hint-limit\" data-if=\"drop_hint_can\">" << ViewText("chat.drop.hint_limit") << "</div>";
  out << "</div></div>";
  return out.str();
}

/** The hold-to-talk bubble (components.rcss `.voice-bubble`): shown while a phone hold records; its box and the level
 *  bars are the chat model's (VoiceComposer). It is a child of the overlay, so its dp position is the window's. */
std::string ShellLayoutRml::VoiceBubbleRml() {
  std::ostringstream out;
  out << "<div class=\"voice-bubble\" data-model=\"chat\" data-if=\"voice_bubble\" "
         "data-class-voice-bubble--armed=\"voice_cancel_zone\" data-style-left=\"voice_bubble_left\" "
         "data-style-top=\"voice_bubble_top\">";
  out << "<div class=\"voice-bubble-material\"></div><div class=\"voice-bubble-body\">";
  out << "<div class=\"voice-bubble-row\" data-if=\"!voice_cancel_zone &amp;&amp; !voice_limit &amp;&amp; "
         "!voice_countdown\">"
         "<div class=\"prompt-voice-dot\"></div><span class=\"voice-bubble-timer\">{{voice_timer}}</span>"
         "<div class=\"voice-bubble-bars\">";
  for (int i = 0; i < 12; ++i) {
    out << "<div class=\"voice-bubble-bar\" data-style-height=\"voice_lv_" << i << "\"></div>";
  }
  out << "</div></div>";
  out << "<div class=\"voice-bubble-row\" data-if=\"!voice_cancel_zone &amp;&amp; (voice_limit || voice_countdown)\">"
         "<span class=\"voice-bubble-timer\" "
         "data-class-voice-bubble-timer--countdown=\"!voice_limit\">{{voice_hint}}</span>"
         "</div>";
  out << "<div class=\"voice-bubble-row voice-bubble-row--armed\" data-if=\"voice_cancel_zone\">"
         "<svg class=\"voice-bubble-bin\" src=\"../icons/v2/trash.svg\" width=\"20\" height=\"20\"></svg>"
      << "<span>" << ViewText("chat.voice.hint_cancel") << "</span></div>";
  out << "<div class=\"voice-bubble-sub\" data-if=\"!voice_cancel_zone &amp;&amp; !voice_limit\">"
      << ViewText("chat.voice.hint_slide_up") << "</div>";
  out << "<div class=\"voice-bubble-sub\" data-if=\"!voice_cancel_zone &amp;&amp; voice_limit\">"
      << ViewText("chat.voice.hint_send") << "</div>";
  out << "<div class=\"voice-bubble-sub\" data-if=\"voice_cancel_zone\">" << ViewText("chat.voice.hint_slide_down")
      << "</div>";
  out << "</div></div>";
  return out.str();
}

ShellLayoutRml::ShellLayoutRml(const ShellState& state, const bool bottom_chrome_open, std::string bottom_chrome_key)
    : state_(state), bottom_chrome_open_(bottom_chrome_open), bottom_chrome_key_(std::move(bottom_chrome_key)) {}

const PaneState* ShellLayoutRml::FindPane(const std::string& key) const {
  for (const PaneState& pane : state_.panes) {
    if (pane.spec.key == key) {
      return &pane;
    }
  }
  return nullptr;
}

bool ShellLayoutRml::ChromeFrostEnabled() const {
  return !state_.reduce_transparency && state_.compact_chrome_frost;
}

std::string ShellLayoutRml::CallSlotKey(const ShellState& state) {
  if (state.column_layout != ColumnLayout::Split) {
    return {};
  }
  if (ShellLayout::ColumnBackShown(state)) {
    return {}; // a page pushed over the column's own has no call slot: the call's card floats (CallPaneCoveredByPage)
  }
  const std::string key = ShellLayout::ColumnKey(state);
  if (!key.empty()) {
    for (const PaneState& pane : state.panes) {
      if (pane.spec.key == key) {
        return key;
      }
    }
    return {};
  }
  const bool has_empty_state =
      state.nav_tab == NavTab::Sessions || state.nav_tab == NavTab::Contacts || state.nav_tab == NavTab::Me;
  return has_empty_state ? "empty" : std::string{};
}

std::string ShellLayoutRml::CallSlotRml(const std::string& key, const char* extra_class) {
  // The ring's card on top, the call going on under it (a ring during a call shows both).
  return "<div class=\"shell-pane-call-slot" + std::string(extra_class) + "\" id=\"pane-call-slot-" + key +
         "\"><div class=\"shell-pane-call-ring\" id=\"pane-call-ring-" + key +
         "\"></div><div class=\"shell-pane-call-live\" id=\"pane-call-live-" + key + "\"></div></div>";
}

std::string ShellLayoutRml::PaneSlot(const std::string& key, const char* extra_class, bool with_composer_slot,
                                     int flex_width_dp, bool with_call_slot) const {
  std::ostringstream out;
  out << "<div class=\"shell-pane shell-pane-" << key;
  if (extra_class && extra_class[0] != '\0') {
    out << ' ' << extra_class;
  }
  out << "\" id=\"pane-" << key << "\"";
  if (flex_width_dp > 0) {
    out << " style=\"flex: 0 1 " << flex_width_dp << "dp;\"";
  }
  out << ">";
  if (with_call_slot) {
    // The call cards' place at the top of the pane, in the page's flow (the chat page has its own, under its header).
    out << CallSlotRml(key, "");
  }
  out << "<div class=\"shell-pane-body\" id=\"pane-body-" << key << "\"></div>";
  if (key == "chat") {
    out << DropHintRml();
  }
  if (with_composer_slot) {
    // The wide composer strip floats over the transcript's end like the phone's bars: its first child is the bar's
    // material (the bar colour, bg-chrome / bg-chrome-blur, and blur), the mount paints above it (rail.rcss).
    const bool frosted = ShellInterruption::ResolveFrost(state_).bottom == CompactChromeFrostSurface::WideComposer &&
                         ChromeFrostEnabled();
    out << "<div class=\"shell-pane-composer-bar\">";
    out << BarMaterial(frosted);
    out << "<div class=\"shell-pane-composer\" id=\"pane-composer-" << key << "\"></div>";
    out << "</div>";
  }
  out << "</div>";
  return out.str();
}

std::string ShellLayoutRml::AskSideSlot() const {
  // Always there beside an open chat, hidden until opened: opening, closing and the beside / drawer choice only change
  // classes (ShellHost::RefreshAskSide / ApplyAskSideFit), never remount the conversation. The panel's own view is
  // mounted into #shell-ask-side-mount while it is open. The close button sits outside that mount, so it survives the
  // panel being cleared from inside its own click.
  std::ostringstream out;
  out << "<div class=\"shell-ask-side" << (state_.ask_side_open ? " shell-ask-side--open" : "")
      << (state_.ask_side_drawer ? " shell-ask-side--drawer" : "") << "\" id=\"shell-ask-side\">";
  out << "<button class=\"shell-ask-side-close\" type=\"button\" title=\"" << ViewText("common.close")
      << "\" data-event-click=\"close_ask_side()\">";
  out << "<svg src=\"../icons/close.svg\" width=\"14\" height=\"14\" crop-to-content=\"true\"></svg></button>";
  out << "<div class=\"shell-ask-side-body\" id=\"shell-ask-side-mount\"></div>";
  out << "</div>";
  return out.str();
}

std::string ShellLayoutRml::ExpandedBase() const {
  std::ostringstream out;
  out << "<div class=\"shell-layer shell-layer-base\" data-model=\"window\">";
  // `shell-pane-row--aux`: the auxiliary pane is open; rail.rcss keeps the older column floors for such a row.
  // `shell-pane-row--frost`: Transparency on and nothing over the base: the conversation's header strip is frosted
  // (its material child, chat.rml), as the phone chat's header is (ShellInterruption::ResolveFrost).
  const bool header_frost =
      ChromeFrostEnabled() && ShellInterruption::ResolveFrost(state_).top == CompactChromeFrostSurface::WidePaneHeader;
  out << "<div class=\"shell-pane-row" << (state_.auxiliary_open ? " shell-pane-row--aux" : "")
      << (header_frost ? " shell-pane-row--frost" : "") << "\">";
  out << "<div class=\"shell-nav-rail\" id=\"shell-nav-rail-mount\"></div>";
  if (ShellLayout::ExpandedTabHasSecondary(state_.nav_tab)) {
    const char* nav_content = ShellLayout::ExpandedNavContentKey(state_.nav_tab);
    const bool collapsed = state_.sidebar_collapsed;
    out << "<div class=\"shell-pane shell-pane-secondary column--list";
    if (collapsed) {
      out << " shell-pane-secondary--collapsed";
    }
    out << "\" id=\"shell-nav-content-mount\" style=\"flex: 0 1 " << state_.sidebar_width_dp << "dp;\">";
    out << "<div class=\"shell-pane-body\" id=\"pane-body-" << nav_content << "\"></div>";
    out << "</div>";
    // Drag handle on the pane's right edge. Collapse / expand lives at the bottom of the nav rail.
    if (!collapsed) {
      out << "<div class=\"shell-splitter\" id=\"shell-pane-splitter\"></div>";
    }
  }
  // The detail column shows the shown stack's top (adaptive-layout AL002): a pushed page, the chat, the settings
  // section, else the tab's first page or its empty state.
  const std::string primary_key = ShellLayout::ColumnKey(state_);
  const PaneState* top_page =
      ShellLayout::Stack(state_).Top() == nullptr ? nullptr : ShellLayout::Stack(state_).TopPage();
  const bool page_on_top = top_page && ShellLayout::Stack(state_).Top()->kind == NavEntryKind::Page;
  if (page_on_top) {
    out << ColumnPage(*top_page);
  } else if (!primary_key.empty()) {
    if (const PaneState* pane = FindPane(primary_key)) {
      // The chat page carries its call slot itself (chat.rml: under the header strip, which is part of that page).
      out << PaneSlot(pane->spec.key, "shell-pane-primary", pane->spec.provides_composer, 0,
                      /*with_call_slot=*/pane->spec.key != "chat");
      if (pane->spec.key == "chat") {
        out << AskSideSlot();
      }
    }
  } else if (state_.nav_tab == NavTab::Sessions || state_.nav_tab == NavTab::Contacts || state_.nav_tab == NavTab::Me) {
    // Nothing picked in the list: say what to do, where the page will be.
    const bool chats = state_.nav_tab == NavTab::Sessions;
    const bool contacts = state_.nav_tab == NavTab::Contacts;
    const std::string title = chats      ? ViewText("shell.chats.empty_title")
                              : contacts ? ViewText("shell.contacts.empty_title")
                                         : ViewText("shell.settings.empty_title");
    const std::string body = chats      ? ViewText("shell.chats.empty_body")
                             : contacts ? ViewText("shell.contacts.empty_body")
                                        : ViewText("shell.settings.empty_body");
    out << "<div class=\"shell-pane shell-pane-primary shell-empty-state\" id=\"shell-empty-"
        << (chats      ? "chat"
            : contacts ? "contacts"
                       : "settings")
        << "\">" << CallSlotRml("empty", " shell-pane-call-slot--empty") << "<p class=\"shell-empty-title\">" << title
        << "</p><p class=\"shell-empty-body\">" << body << "</p></div>";
  }
  if (state_.auxiliary_open) {
    for (const PaneState& pane : state_.panes) {
      if (pane.spec.role == PaneRole::Auxiliary) {
        // Drag handle on the pane's left edge.
        out << "<div class=\"shell-splitter\" id=\"shell-aux-splitter\"></div>";
        out << PaneSlot(pane.spec.key, "shell-pane-auxiliary", false, state_.auxiliary_width_dp);
      }
    }
  }
  out << "</div></div>";
  return out.str();
}

std::string ShellLayoutRml::CompactBase() const {
  const CompactChromeFrost frosts = ShellInterruption::ResolveFrost(state_);
  const CompactChromeFrostSurface frost = frosts.top;
  const bool frost_enabled = ChromeFrostEnabled();
  const bool solid = state_.reduce_transparency;
  std::ostringstream out;
  out << "<div class=\"shell-layer shell-layer-base shell-layer-compact\" id=\"shell-base-layer\" "
         "data-model=\"window\">";

  const bool chat_shown = ShellLayout::ChatOpen(state_);
  if (!chat_shown) {
    const bool home_inline = state_.nav_tab == NavTab::Home;
    out << "<div class=\"shell-nav-page";
    if (home_inline) {
      out << " shell-nav-page--home";
    }
    // A list clears no capsule beside the rail. Under a pushed page it keeps the room it has on top, so it does not move
    // while the page slides away.
    if (state_.rail) {
      out << " shell-nav-page--no-tab-bar";
    }
    // Under the first page pushed over it: drifted left and dimmed, and it moves with the page (Slide::Push).
    const bool under = ShellLayout::NavPageUnderTransient(state_);
    if (under) {
      out << " shell-nav-page--under";
    }
    out << "\" id=\"shell-nav-page\">";
    if (const char* nav_content = ShellLayout::NavContentKey(state_.nav_tab)) {
      out << "<div class=\"shell-pane-body\" id=\"pane-body-" << nav_content << "\"></div>";
    } else if (home_inline) {
      out << "<div class=\"shell-pane-body\" id=\"pane-body-home\"></div>";
    }
    if (under) {
      out << "<div class=\"shell-under-dim\"></div>";
    }
    out << "</div>";
  } else if (state_.nav_tab == NavTab::Sessions) {
    // Under the chat pushed over it: drifted left and dimmed, and it moves with the chat (Slide::Push).
    out << "<div class=\"shell-nav-page shell-nav-page--under\" id=\"shell-nav-page\">";
    out << "<div class=\"shell-pane-body\" id=\"pane-body-sidebar\"></div>";
    out << "<div class=\"shell-under-dim\"></div>";
    out << "</div>";
  }

  if (chat_shown) {
    out << "<div class=\"shell-chat-overlay";
    if (!solid && frost_enabled) {
      out << (kVoiceBubbleBlur ? " shell-chat-overlay--frost" : " shell-chat-overlay--glass");
    }
    if (ShellLayout::ChatUnderTransient(state_)) {
      out << " shell-chat-overlay--under"; // a page pushed over the chat (a contact, the group's info) covers it
    }
    out << "\" id=\"shell-chat-overlay\">";
    // No bar of its own: the back, the chat's header, its buttons and the bar's material are the stack bar's (StackBar,
    // chat_bar.rml), above the transcript, which runs up under it.
    out << "<div class=\"shell-pane-body\" id=\"pane-body-chat\"></div>";
    // The composer bar is clear (TODO #202: a floating pill and two round buttons, the transcript scrolls under them);
    // its height is the mount's, whose content is replaced on every mount.
    out << "<div class=\"shell-composer-bar\">";
    out << "<div class=\"shell-composer-mount surface-chrome" << (solid ? " surface-chrome--solid" : "")
        << "\" id=\"shell-composer-mount\"></div>";
    out << "</div>";
    out << VoiceBubbleRml();
    out << DropHintRml();
    if (ShellLayout::ChatUnderTransient(state_)) {
      out << "<div class=\"shell-under-dim\"></div>";
    }
    out << "</div>";
  }

  if (state_.auxiliary_open) {
    out << "<div class=\"shell-sheet-scrim\" data-event-click=\"toggle_auxiliary()\"></div>";
    out << "<div class=\"shell-sheet shell-sheet-auxiliary shell-sheet-compact surface-chrome";
    if (solid) {
      out << " surface-chrome--solid";
    }
    out << "\" id=\"shell-auxiliary-sheet\">";
    out << "<div class=\"shell-sheet-compact-chrome "
        << SurfaceChromeClass(CompactChromeFrostSurface::AuxiliarySheetChrome, frost, frost_enabled, solid)
        << "\"></div>";
    for (const PaneState& pane : state_.panes) {
      if (pane.spec.role == PaneRole::Auxiliary) {
        out << PaneSlot(pane.spec.key, nullptr);
      }
    }
    out << "</div>";
  }

  // The tab bar on a tab's first page only (ShellLayout::TabBarShown, NV008).
  if (ShellLayout::TabBarShown(state_)) {
    out << "<div class=\"shell-bottom-chrome";
    if (frosts.bottom == CompactChromeFrostSurface::BottomNav && frost_enabled) {
      out << " shell-bottom-chrome--frost";
    }
    if (solid) {
      out << " shell-bottom-chrome--solid";
    }
    if (state_.nav_tab == NavTab::Home) {
      // Home: the tab bar takes the ask-AI dock's colour, one bottom area with no line or seam between them.
      out << " shell-bottom-chrome--home";
    }
    // No fade or bar colour above it: the tabs are a floating capsule with the content running under it (nav_rail.rml).
    out << "\" id=\"shell-bottom-chrome\">";
    out << "<div class=\"shell-nav-rail shell-nav-rail--compact shell-nav-rail--capsule\" "
           "id=\"shell-nav-rail-mount\"></div>";
    out << "</div>";
  }

  out << "</div>";
  return out.str();
}

std::string ShellLayoutRml::ColumnPage(const PaneState& page) const {
  // A pushed page in the wide layout's detail column, with a bar of its own and its back (none for a list's pick with
  // nothing under it: the list is beside it). Its pane is a `shell-page`, as the phone's is (TransientPage): a page's
  // own look and scroll key on that, the same in both layouts; only where it sits and its bar differ
  // (projects/adaptive-layout CURRENT_STATE § One page mechanism).
  std::ostringstream out;
  const bool back = ShellLayout::ColumnBackShown(state_);
  out << "<div class=\"shell-pane shell-pane-primary shell-column-page" << (back ? " shell-column-page--back" : "")
      << "\" id=\"shell-column-page\">";
  if (back) {
    out << "<div class=\"shell-transient-chrome surface-chrome"
        << (state_.reduce_transparency ? " surface-chrome--solid" : "") << "\">";
    out << "<button class=\"shell-back-btn\" type=\"button\" data-event-click=\"transient_back()\">"
           "<svg src=\"../icons/v2/back.svg\"></svg>"
           "</button>";
    out << "</div>";
  }
  // A list's pick is the column's own page, with the call's place at its top as the chat has; a page pushed over
  // something covers it, and the call's card floats (CallPaneCoveredByPage).
  out << PaneSlot(page.spec.key, back ? "shell-pane-transient shell-page" : "shell-pane-picked shell-page", false, 0,
                  /*with_call_slot=*/!back);
  out << "</div>";
  return out.str();
}

std::string ShellLayoutRml::TransientLayer() const {
  const PaneState* top = ShellLayout::Stack(state_).TopPage();
  if (!top || state_.column_layout != ColumnLayout::Stacked) {
    return {}; // the wide layout's pages are in its detail column (ColumnPage)
  }
  std::string out;
  if (const PaneState* under = ShellLayout::TransientUnder(state_)) {
    out += TransientPage(*under, /*under=*/true);
  }
  out += TransientPage(*top, /*under=*/false);
  return out;
}

std::string ShellLayoutRml::TransientPage(const PaneState& page, const bool under) const {
  std::ostringstream out;
  // The phone's pushed page (the wide layout's are in its column: ColumnPage), a `shell-page` as that one is. The
  // layer has the compact class too, for the phone styles not yet moved onto the page. Its bar is the stack bar (chevron, title, items and material: projects/nav-stacks
  // NV001), above this layer; the page runs up under it.
  out << "<div class=\"shell-layer shell-layer-transient shell-layer-compact"
      << (under ? " shell-layer-transient--under" : "") << "\" id=\""
      << (under ? "shell-transient-under" : "shell-transient-layer") << "\" data-model=\"window\">";
  if (!under || !ShellLayout::TransientUnderBlank(state_)) {
    out << PaneSlot(page.spec.key, "shell-pane-transient shell-page");
  }
  if (under) {
    out << "<div class=\"shell-under-dim\"></div>";
  }
  out << "</div>";
  return out.str();
}

std::string ShellLayoutRml::Overlays() const {
  std::ostringstream out;
  for (const OverlayEntry& overlay : state_.overlay_stack) {
    // The scanner and the picture viewer are also edge to edge on a desktop computer, in any window width (the camera
    // and the picture show larger; an iPad's expanded layout keeps the framed panel). Their own class: the phone's
    // rules do not apply there.
    const bool computer_scan =
        overlay.full_screen && (overlay.key == "qr_scan" || overlay.key == "picture_viewer") && state_.desktop_computer;
    if (overlay.full_screen && (!state_.rail || computer_scan)) {
      // Phone full-screen page (the scanner): no scrim, frame or close button; the view has its own back. ShellHost
      // lifts the layer under the status bar and pads the body by the safe areas.
      out << "<div class=\"shell-layer shell-layer-overlay shell-layer-full-screen\" id=\"shell-full-screen-"
          << overlay.id << "\" data-model=\"window\">";
      out << "<div class=\"shell-overlay-body " << (computer_scan ? "shell-layer-computer" : "shell-layer-compact")
          << "\" id=\"overlay-body-" << overlay.id << "\"></div>";
      out << "</div>";
      continue;
    }
    if (overlay.page_sheet && !state_.rail) {
      // Phone page sheet: the scrim dims the page behind; ShellHost slides the sheet in and attaches its drag
      // (ShellPageSheetGesture). The view keeps its own Cancel and its title row (.sheet-header); the close button
      // sits at the right end of that row: a 44dp target around a small grey disc with the X. A sheet with its own bar
      // (PaneSpec::own_bar: a sheet with steps) has its Cancel there instead of the X.
      // The stop's class sets the top edge (ShellHost switches to full height while the keyboard is up); at half and
      // small the page behind is dimmed less.
      const SheetDetent detent = overlay.sheet_detent;
      const char* stop = detent == SheetDetent::Small   ? " shell-page-sheet--small"
                         : detent == SheetDetent::Half  ? " shell-page-sheet--half"
                         : detent == SheetDetent::Large ? " shell-page-sheet--large"
                                                        : "";
      const char* layer_stop = detent == SheetDetent::Small  ? " shell-layer-sheet--small"
                               : detent == SheetDetent::Half ? " shell-layer-sheet--half"
                                                             : "";
      out << "<div class=\"shell-layer shell-layer-overlay shell-layer-sheet" << layer_stop
          << "\" data-model=\"window\">";
      out << "<div class=\"shell-scrim\" data-event-click=\"close_layer(" << overlay.id << ")\"></div>";
      // The view's key as a modifier class: a page with its own edge-to-edge rows (New chat) drops the side padding.
      // Frosted bars inside it (the ask-AI panel's input bar) follow the Transparency setting like the top bars.
      out << "<div class=\"shell-page-sheet shell-page-sheet--" << overlay.key << stop
          << (ChromeFrostEnabled() ? " shell-page-sheet--frost" : "") << "\" id=\"shell-page-sheet-" << overlay.id
          << "\">";
      out << "<div class=\"shell-page-sheet-grabber\"></div>";
      if (!overlay.own_bar) {
        out << "<button class=\"shell-close-btn shell-page-sheet-close\" type=\"button\" "
               "data-event-click=\"close_layer("
            << overlay.id << ")\">";
        out << "<span class=\"sheet-icon-disc\"><svg src=\"../icons/v2/close.svg\" width=\"12\" "
               "height=\"12\"></svg></span>";
        out << "</button>";
      }
      // The compact class: a phone page shown in a sheet (New chat) keeps its phone styles.
      out << "<div class=\"shell-overlay-body shell-layer-compact\" id=\"overlay-body-" << overlay.id << "\"></div>";
      out << "</div></div>";
      continue;
    }
    // A modal desktop panel (PaneSpec::modal): the scrim covers the whole window (over the rail, the lists, the status
    // bar; ShellHost::ApplySafeAreaLayout reaches both it and the stage out of #shell-root), and the frame sits in a
    // stage that centres it in the window; clicks pass the stage to the scrim.
    const bool modal = overlay.modal && state_.rail;
    out << "<div class=\"shell-layer shell-layer-overlay" << (modal ? " shell-layer-modal" : "")
        << "\" data-model=\"window\">";
    // The scrim class is emitted once: for every modal layer (the forward progress card) and for the send-preview tray.
    out << "<div class=\"shell-scrim" << (modal || overlay.key == "picture_send" ? " shell-scrim--" + overlay.key : "")
        << "\"" << (modal ? " id=\"shell-modal-scrim-" + std::to_string(overlay.id) + "\"" : "")
        << " data-event-click=\"close_layer(" << overlay.id << ")\"></div>";
    if (modal) {
      out << "<div class=\"shell-modal-stage shell-modal-stage--" << overlay.key << "\" id=\"shell-modal-stage-"
          << overlay.id << "\">";
    }
    // The send-preview tray (picture_send) is frosted while Transparency is on (rail.rcss: the tray's own material).
    out << "<div class=\"shell-frame shell-frame--" << overlay.key
        << (overlay.key == "picture_send" && ChromeFrostEnabled() ? " shell-frame--frost" : "")
        << (modal && !ChromeFrostEnabled() ? " shell-frame--solid" : "") << "\" id=\"shell-frame-" << overlay.id
        << "\">";
    out << "<button class=\"shell-close-btn\" type=\"button\" data-event-click=\"close_layer(" << overlay.id << ")\">";
    out << "<svg src=\"../icons/close.svg\" width=\"16\" height=\"16\" crop-to-content=\"true\"></svg>";
    out << "</button>";
    out << "<div class=\"shell-overlay-body\" id=\"overlay-body-" << overlay.id << "\"></div>";
    out << "</div>";
    if (modal) {
      out << "</div>";
    }
    out << "</div>";
  }
  return out.str();
}

std::string ShellLayoutRml::BottomChrome() const {
  if (!bottom_chrome_open_ || bottom_chrome_key_.empty()) {
    return {};
  }
  std::ostringstream out;
  // No scrim: IME-replacement chrome; chat stays interactive (back / toggle dismiss).
  out << "<div class=\"shell-layer shell-layer-emoji-keyboard\" data-model=\"window\">";
  out << "<div class=\"shell-emoji-keyboard-panel surface-chrome";
  if (state_.reduce_transparency) {
    out << " surface-chrome--solid";
  }
  out << "\" id=\"shell-emoji-keyboard-panel\">";
  // A keyboard, not a sheet: the composer's colour runs on into it with no edge.
  out << "<div class=\"shell-emoji-keyboard-body\" id=\"shell-bottom-chrome-body\"></div>";
  out << "</div></div>";
  return out.str();
}

bool ShellLayoutRml::DialogButtonsStacked(const std::string& cancel_label, const std::string& ok_label) {
  // Two buttons share the 270dp card side by side (17dp text, a few dp of padding each); a label that would
  // not fit in half of it sends the pair to a column, like UIAlertController does.
  constexpr float kCjkDp = 17.f;
  constexpr float kLatinDp = 9.f;
  constexpr float kHalfButtonTextDp = 112.f;
  const auto text_width = [](const std::string& label) {
    float width = 0.f;
    for (const unsigned char c : label) {
      if (c >= 0xE0) {
        width += kCjkDp; // lead byte of a 3-byte sequence (CJK)
      } else if (c < 0x80) {
        width += kLatinDp;
      }
    }
    return width;
  };
  return text_width(cancel_label) > kHalfButtonTextDp || text_width(ok_label) > kHalfButtonTextDp;
}

std::string ShellLayoutRml::Dialog() const {
  if (!state_.dialog.active) {
    return {};
  }
  std::ostringstream out;
  out << "<div class=\"shell-layer shell-layer-dialog\" data-model=\"window\">";
  if (state_.dialog.show_cancel) {
    out << "<div class=\"shell-scrim\" data-event-click=\"dialog_cancel()\"></div>";
  } else {
    out << "<div class=\"shell-scrim\" data-event-click=\"dialog_ok()\"></div>";
  }
  const std::string ok_label =
      state_.dialog.ok_label.empty() ? ViewText("common.ok") : std::string(state_.dialog.ok_label.c_str());
  const std::string cancel_label =
      state_.dialog.cancel_label.empty() ? ViewText("common.cancel") : std::string(state_.dialog.cancel_label.c_str());
  const bool has_alt = !state_.dialog.alt_label.empty();
  // Three buttons never share one row on the phone's 270dp card; an alert's second button goes beside OK when both fit.
  const bool stacked = state_.dialog.show_cancel
                           ? has_alt || DialogButtonsStacked(cancel_label, ok_label)
                           : has_alt && DialogButtonsStacked(state_.dialog.alt_label.c_str(), ok_label);
  const bool split = state_.dialog.show_cancel || has_alt;
  out << "<div class=\"shell-dialog shell-dialog--alert"
      << (state_.dialog.destructive ? " shell-dialog--destructive" : "") << "\">";
  out << "<div class=\"shell-dialog-body\">";
  out << "<h2 class=\"heading-2 shell-dialog-title\">{{dialog_title}}</h2>";
  out << "<p class=\"text shell-dialog-message\">{{dialog_message}}</p>";
  out << "<div class=\"shell-note-line row\" data-if=\"dialog_note_line != ''\">"
         "<span class=\"text muted\">{{dialog_note_line}}</span>"
         "<button class=\"settings-q-btn\" type=\"button\" data-event-click=\"dialog_toggle_note()\">"
         "<svg class=\"settings-q-icon\" src=\"../icons/v2/help-circle.svg\" width=\"20\" height=\"20\"></svg>"
         "</button></div>";
  out << "<p class=\"text muted shell-note-text\" data-if=\"dialog_note_line != '' && dialog_note_open\">"
         "{{dialog_note_text}}</p>";
  out << "<label class=\"shell-dialog-checkbox row\" data-if=\"dialog_show_checkbox\">";
  out << "<input type=\"checkbox\" data-value=\"dialog_checkbox_checked\" "
         "data-event-change=\"dialog_toggle_checkbox()\"/>";
  out << "<span>{{dialog_checkbox_label}}</span>";
  out << "</label>";
  out << "<input class=\"shell-dialog-prompt\" type=\"text\" data-if=\"dialog_show_prompt\" "
         "data-value=\"dialog_prompt_value\"/>";
  out << "</div>";
  out << "<div class=\"shell-dialog-actions row" << (stacked ? " shell-dialog-actions--stack" : "") << "\">";
  out << "<button class=\"btn btn-secondary shell-dialog-cancel\" data-if=\"dialog_show_cancel\" "
         "data-event-click=\"dialog_cancel()\">"
      << cancel_label << "</button>";
  if (has_alt) {
    out << "<button class=\"btn btn-secondary shell-dialog-cancel shell-dialog-alt\" "
           "data-event-click=\"dialog_alt()\">"
        << state_.dialog.alt_label.c_str() << "</button>";
  }
  out << "<button class=\"btn btn-primary shell-dialog-ok" << (split ? " shell-dialog-ok--split" : "")
      << "\" data-event-click=\"dialog_ok()\">" << ok_label << "</button>";
  out << "</div></div></div>";
  return out.str();
}

// The recovery-phrase entry page (restore with the 24 words): a page of its own, not a card over the dimmed start page.
// A title, the 24 numbered cells (three to a row, as on the page that shows the phrase), then Continue, the saved copy and Back. No caption: the cells say what to do. The cells' own rules are PhraseCells (src/view/pin/PhraseCells.h).
std::string ShellLayoutRml::PhrasePage() const {
  std::ostringstream out;
  out << "<div class=\"shell-layer shell-layer-dialog shell-pin-gate-layer--page\" data-model=\"window\">";
  out << "<div class=\"shell-dialog shell-pin-gate shell-pin-gate--page\">";
  // The page's head: the title, centred. Back is the neutral button at the foot of the column, like the other gate pages.
  out << "<div class=\"shell-pin-gate-page-head\">";
  out << "<h2 class=\"heading-2 shell-dialog-title\">{{pin_gate_title}}</h2>";
  out << "</div>";
  out << "<div class=\"shell-pin-gate-page-scroll\">";
  out << "<div class=\"recovery-grid phrase-grid\">";
  out << "<div data-for=\"cell : pin_gate_phrase_cells\" class=\"recovery-cell\">";
  out << "<div class=\"recovery-card phrase-card\" data-class-phrase-bad=\"cell.bad\">";
  out << "<span class=\"recovery-num\">{{cell.n}}</span>";
  out << "<input class=\"recovery-word phrase-input\" type=\"text\" data-value=\"cell.text\" maxlength=\"512\" "
         "data-event-change=\"pin_gate_cell_input(cell.n)\" data-event-keydown=\"pin_gate_cell_key(cell.n)\" "
         "data-event-textinput=\"pin_gate_cell_text(cell.n)\" "
         "data-event-blur=\"pin_gate_cell_blur(cell.n)\" data-event-focus=\"pin_gate_cell_focus(cell.n)\"/>";
  out << "</div></div></div>";
  out << "<p class=\"text shell-pin-gate-error\">{{pin_gate_error}}</p>";
  // The button column sits right under the grid (the page scrolls when it does not fit): Continue, the saved copy, Back.
  // The picked file is said once on the pill; the copy button then carries its name, so the page still shows that a
  // saved copy is attached.
  out << "<div class=\"shell-dialog-actions row\">";
  out << "<button class=\"btn btn-primary\" data-event-click=\"pin_gate_submit()\">" << ViewText("common.continue")
      << "</button>";
  out << "<button class=\"btn btn-secondary shell-pin-gate-copy\" data-event-click=\"pin_gate_use_saved_copy()\">"
      << "<span data-if=\"pin_gate_saved_copy_name == ''\">" << ViewText("pin.phrase_use_saved_copy") << "</span>"
      << "<span data-if=\"pin_gate_saved_copy_name != ''\">" << ViewText("pin.phrase_saved_copy")
      << " {{pin_gate_saved_copy_name}}</span></button>";
  out << "<button class=\"btn btn-neutral\" data-event-click=\"pin_gate_cancel()\">" << ViewText("common.back")
      << "</button>";
  out << "</div>";
  out << "</div></div></div>";
  return out.str();
}

std::string ShellLayoutRml::PinGate() const {
  if (!state_.pin_gate.active) {
    return {};
  }
  if (state_.pin_gate.link_paste_mode && state_.pin_gate.phrase_flow) {
    return PhrasePage();
  }
  std::ostringstream out;
  // Over the "Incoming call, connecting…" page: the scrim goes clear and the card steps below its title (rcss).
  // The link page on a desktop computer (any window width): a card that fits the window, its own footer, and, in a wide
  // window, the code beside the steps. A phone and an iPad keep the page below as it was.
  const bool link_page = state_.pin_gate.link_paste_mode && !state_.pin_gate.phrase_flow;
  const bool computer_link = link_page && state_.desktop_computer;
  const bool two_columns = computer_link && state_.link_two_columns;
  out << "<div class=\"shell-layer shell-layer-dialog"
      << (state_.call_ring.awaiting_invite ? " shell-pin-gate--over-call" : "")
      << (computer_link ? " shell-pin-gate-layer--computer" : "") << "\" data-model=\"window\">";
  out << "<div class=\"shell-scrim\"></div>";
  const bool frost = ChromeFrostEnabled();
  out << "<div class=\"shell-dialog shell-pin-gate" << (frost ? " shell-pin-gate--frost" : "")
      << (link_page ? " shell-pin-gate--link" : "")
      << (link_page && !computer_link && !state_.rail ? " shell-pin-gate--compact" : "")
      << (computer_link ? " shell-pin-gate--computer" : "") << (two_columns ? " shell-pin-gate--two-columns" : "")
      << "\">";
  if (frost) {
    out << "<div class=\"bar-material bar-material--frost shell-pin-gate-material\"></div>";
  }
  out << "<h2 class=\"heading-2 shell-dialog-title\">{{pin_gate_title}}</h2>";
  if (computer_link) {
    out << "<div class=\"shell-pin-gate-body\">";
  }
  if (two_columns) {
    // Left: the code and Copy as text. Right (opened here, closed before the footer): everything else.
    out << "<div class=\"shell-pin-gate-cols\">";
    // The column is as wide as the code (a column left to size itself took the whole row).
    out << "<div class=\"shell-pin-gate-offer shell-pin-gate-col-code\" data-style-width=\"pin_gate_link_qr_side\" "
           "data-if=\"pin_gate_link_paste_mode && !pin_gate_phrase_flow && pin_gate_link_offer_qr_rml != '' && "
           "!pin_gate_link_screen2 && !pin_gate_link_expired\">";
    out << "<svg class=\"shell-pin-gate-qr\" viewBox=\"0 0 100 100\" data-style-width=\"pin_gate_link_qr_side\" "
           "data-style-height=\"pin_gate_link_qr_side\" data-rml=\"pin_gate_link_offer_qr_rml\"></svg>";
    out << "<button class=\"btn btn-secondary shell-pin-gate-copy\" data-event-click=\"pin_gate_copy_offer()\">"
        << ViewText("pin.link_copy_offer") << "</button>";
    out << "<p class=\"text muted shell-pin-gate-hint\">" << ViewText("pin.link_send_text_hint") << "</p>";
    out << "</div>";
    out << "<div class=\"shell-pin-gate-col-steps\">";
  }
  // The link page's message is its step 1 (a numbered line); every other page keeps the plain message.
  out << "<p class=\"text shell-dialog-message\" data-if=\"!pin_gate_link_paste_mode || pin_gate_phrase_flow\">"
         "{{pin_gate_message}}</p>";
  out << "<p class=\"text shell-pin-gate-error\">{{pin_gate_error}}</p>";
  out << "<p class=\"text muted shell-pin-gate-note\" data-if=\"pin_gate_biometric_hint != ''\">"
         "{{pin_gate_biometric_hint}}</p>";
  // The fork (DEV/DESIGN-register-later.md): over old data that cannot be opened, all three choices (each asks first,
  // then clears it: Continue / Cancel); after "I already have an account", the phrase, linking and Back only.
  out << "<div class=\"shell-pin-gate-chooser\" data-if=\"pin_gate_identity_fork_mode\">";
  if (state_.pin_gate.fork_confirm) {
    out << "<button class=\"btn btn-primary\" data-event-click=\"pin_gate_fork_confirm()\">"
        << ViewText("common.continue") << "</button>";
    out << "<button class=\"btn btn-neutral\" data-event-click=\"pin_gate_cancel()\">" << ViewText("common.cancel")
        << "</button>";
  } else {
    if (!state_.pin_gate.fork_restore_only) {
      out << "<button class=\"btn btn-primary\" data-event-click=\"pin_gate_identity_new()\">"
          << ViewText("pin.identity_new") << "</button>";
    }
    out << "<button class=\"btn " << (state_.pin_gate.fork_restore_only ? "btn-primary" : "btn-secondary")
        << "\" data-event-click=\"pin_gate_identity_link()\">" << ViewText("pin.identity_link") << "</button>";
    out << "<button class=\"btn " << (state_.pin_gate.fork_restore_only ? "btn-secondary" : "btn-ghost")
        << "\" data-event-click=\"pin_gate_identity_phrase()\">" << ViewText("pin.identity_phrase") << "</button>";
    if (state_.pin_gate.fork_restore_only) {
      out << "<button class=\"btn btn-neutral\" data-event-click=\"pin_gate_identity_back()\">"
          << ViewText("common.back") << "</button>";
    }
  }
  out << "</div>";
  out << "<div class=\"shell-pin-gate-chooser\" data-if=\"pin_gate_chooser_mode\">";
  out << "<button class=\"btn btn-primary\" data-event-click=\"pin_gate_set_pin()\">" << ViewText("pin.set_pin")
      << "</button>";
  out << "<button class=\"btn btn-secondary\" data-event-click=\"pin_gate_use_default()\">"
      << ViewText("pin.just_continue") << "</button>";
  out << "<button class=\"btn btn-neutral\" data-event-click=\"pin_gate_cancel()\">" << ViewText("common.back")
      << "</button>";
  out << "</div>";
  // The link page (M027), two screens. Screen 1: the new device's one-time offer as a QR code for the main device to scan,
  // the 4 digits to compare under it, Next; the text form hides behind "Can't scan? Use text" (a computer shows it).
  // Screen 2: the main device's reply, scanned (a phone opens the camera at once) or pasted, no field: it is over a
  // kilobyte, B166/B167. An expired code shows nothing of itself on either screen, only "Make a new one".
  const bool computer = state_.desktop_computer;
  out << "<div class=\"shell-pin-gate-screen\" data-if=\"pin_gate_link_paste_mode && !pin_gate_phrase_flow && "
         "!pin_gate_link_screen2 && !pin_gate_link_expired && pin_gate_link_offer_qr_rml != ''\">";
  out << "<p class=\"text shell-pin-gate-lead\">" << ViewText("pin.link_scan_this") << "</p>";
  out << "<p class=\"text muted shell-pin-gate-sub\">" << ViewText("pin.link_main_path") << "</p>";
  out << "<div class=\"shell-pin-gate-offer" << (two_columns ? " shell-pin-gate-digits" : "") << "\">";
  if (!two_columns) {
    out << "<svg class=\"shell-pin-gate-qr\" viewBox=\"0 0 100 100\" data-style-width=\"pin_gate_link_qr_side\" "
           "data-style-height=\"pin_gate_link_qr_side\" data-rml=\"pin_gate_link_offer_qr_rml\""
        << (computer ? "" : " data-event-click=\"pin_gate_open_qr()\"") << "></svg>";
  }
  out << "<p class=\"text muted shell-pin-gate-code-label\">" << ViewText("pin.link_offer_code") << "</p>";
  out << "<p class=\"shell-pin-gate-code\">{{pin_gate_link_offer_code}}</p>";
  out << "<p class=\"text muted shell-pin-gate-valid\">{{pin_gate_link_valid}}</p>";
  out << "</div>";
  out << "<button class=\"btn btn-primary shell-pin-gate-next\" data-event-click=\"pin_gate_link_next()\">"
      << ViewText("pin.link_next") << "</button>";
  if (!computer) {
    out << "<button class=\"btn btn-secondary shell-pin-gate-link\" data-event-click=\"pin_gate_link_toggle_text()\">"
        << ViewText("pin.link_use_text") << "</button>";
  }
  if (!two_columns) {
    // A phone has no copy button: "Can't scan? Use text" above copies at once and opens the helper line.
    if (computer) {
      out << "<button class=\"btn btn-secondary shell-pin-gate-copy\" data-event-click=\"pin_gate_copy_offer()\">"
          << ViewText("pin.link_copy_offer") << "</button>";
    }
    out << "<p class=\"text muted shell-pin-gate-hint\" " << (computer ? "" : "data-if=\"pin_gate_link_text_open\"")
        << ">" << ViewText("pin.link_send_text_hint") << "</p>";
  }
  out << "</div>";
  // The 4 digits stay on screen 2 too, up to the end (apart from the return block, which a pasted code hides): the main
  // device asks for them there.
  out << "<div class=\"shell-pin-gate-offer" << (two_columns ? " shell-pin-gate-digits" : "")
      << "\" data-if=\"pin_gate_link_paste_mode && !pin_gate_phrase_flow && pin_gate_link_screen2 && "
         "!pin_gate_link_expired && pin_gate_link_offer_code != ''\">";
  out << "<p class=\"text muted shell-pin-gate-code-label\">" << ViewText("pin.link_offer_code") << "</p>";
  out << "<p class=\"shell-pin-gate-code\">{{pin_gate_link_offer_code}}</p>";
  out << "</div>";
  out << "<div class=\"shell-pin-gate-return\" data-if=\"pin_gate_link_paste_mode && !pin_gate_phrase_flow && "
         "pin_gate_link_screen2 && !pin_gate_link_expired && !pin_gate_payload_hidden\">";
  out << "<p class=\"text shell-pin-gate-lead\">" << ViewText("pin.link_scan_main") << "</p>";
  // A desktop computer (not an iPad, and a narrow window still is one): its camera cannot read a phone screen, so Paste
  // leads and Scan is the second choice, with the way to carry the text over in one caption. A phone keeps Scan first and
  // Paste as a quiet link.
  const std::string scan_button = std::string("<button class=\"btn ") + (computer ? "btn-secondary" : "btn-primary") +
                                  (computer ? " shell-pin-gate-scan" : " shell-pin-gate-scan shell-pin-gate-link") +
                                  "\" data-if=\"pin_gate_link_can_scan\" data-event-click=\"pin_gate_scan_reply()\">" +
                                  ViewText("pin.link_scan_reply") + "</button>";
  if (computer) {
    out << "<div class=\"link-btn-row\">";
    out << "<button class=\"btn btn-primary shell-pin-gate-paste\" data-event-click=\"pin_gate_paste()\">"
        << ViewText("pin.paste_button") << "</button>" << scan_button;
    out << "</div>";
    out << "<p class=\"text muted shell-pin-gate-computer-note\">" << ViewText("pin.link_computer_note") << "</p>";
  } else {
    out << scan_button;
    out << "<button class=\"btn btn-secondary shell-pin-gate-link shell-pin-gate-paste\" "
           "data-event-click=\"pin_gate_paste()\">"
        << ViewText("pin.link_paste_instead") << "</button>";
  }
  out << "</div>";
  out << "<div class=\"shell-pin-gate-expired\" data-if=\"pin_gate_link_paste_mode && !pin_gate_phrase_flow && "
         "pin_gate_link_expired\">";
  out << "<p class=\"text shell-pin-gate-lead\">" << ViewText("pin.link_expired") << "</p>";
  out << "<button class=\"btn btn-primary shell-pin-gate-new\" data-event-click=\"pin_gate_link_new()\">"
      << ViewText("pin.link_make_new") << "</button>";
  out << "</div>";
  // B166/B167: a transfer code is a multi-KB blob; rendering it in the textarea froze the app. Once a paste is too big
  // to render we keep it in the model (submit uses it) but do NOT show it -- a short confirmation + Clear instead.
  out << "<button class=\"btn btn-secondary\" "
         "data-if=\"pin_gate_link_paste_mode && pin_gate_payload_hidden\" "
         "data-event-click=\"pin_gate_clear_payload()\">"
      << ViewText("pin.clear_pasted") << "</button>";
  if (computer_link) {
    out << (two_columns ? "</div></div></div>" : "</div>"); // the right column, the columns, the body
  }
  if (state_.pin_gate.biometric_first) {
    PinGateBiometricFirst(out);
  } else if (state_.pin_gate.keypad) {
    PinGateKeypad(out);
  } else {
    PinGateFields(out);
  }
  // PIN grace window: a call waits for the locked phone's unlock; the PIN stays one tap away.
  out << "<button class=\"btn btn-secondary\" data-if=\"pin_gate_waiting_device_unlock\" "
         "data-event-click=\"pin_gate_use_pin_instead()\">"
      << ViewText("pin.unlock_use_pin_instead") << "</button>";
  out << "<button class=\"btn btn-ghost\" data-if=\"pin_gate_unlock_mode && !pin_gate_waiting_device_unlock\" "
         "data-event-click=\"pin_gate_forgot_toggle()\">"
      << ViewText("pin.forgot_link") << "</button>";
  out << "<p class=\"text muted shell-pin-gate-note\" data-if=\"pin_gate_unlock_mode && pin_gate_forgot_open\">"
      << ViewText("pin.forgot_explain") << "</p>";
  out << "</div></div>";
  return out.str();
}

bool ShellLayoutRml::PinGateFocusesField(const PinGateState& gate) {
  return gate.active && !gate.keypad && !gate.biometric_first && !gate.chooser_mode && !gate.identity_fork_mode &&
         !gate.link_paste_mode && !gate.waiting_device_unlock;
}

// The field mode: the PIN (and a new PIN's confirmation) in password fields with the system keyboard; Continue submits.
void ShellLayoutRml::PinGateFields(std::ostringstream& out) const {
  out << "<input id=\"" << kPinGateFieldId
      << "\" class=\"field shell-pin-gate-input\" type=\"password\" "
         "data-if=\"!pin_gate_chooser_mode && !pin_gate_identity_fork_mode && !pin_gate_link_paste_mode && "
         "!pin_gate_waiting_device_unlock\" "
         "data-value=\"pin_gate_pin\" placeholder=\""
      << ViewText("pin.placeholder") << "\"/>";
  out << "<input class=\"field shell-pin-gate-input\" type=\"password\" "
         "data-if=\"pin_gate_ask_confirm && !pin_gate_chooser_mode\" data-value=\"pin_gate_pin_confirm\" "
         "placeholder=\""
      << ViewText("pin.confirm_placeholder") << "\"/>";
  out << "<div class=\"shell-dialog-actions row\" "
         "data-if=\"!pin_gate_chooser_mode && !pin_gate_identity_fork_mode && !pin_gate_waiting_device_unlock\">";
  out << "<button class=\"btn btn-secondary\" data-if=\"pin_gate_create_mode\" "
         "data-event-click=\"pin_gate_cancel()\">"
      << ViewText("pin.not_now") << "</button>";
  out << "<button class=\"btn btn-secondary\" data-if=\"pin_gate_verify_mode || pin_gate_change_mode\" "
         "data-event-click=\"pin_gate_cancel()\">"
      << ViewText("common.cancel") << "</button>";
  // On the link page Back is a full-width quiet button in the buttons' column (a computer keeps its footer pair).
  out << "<button class=\"btn " << (state_.desktop_computer ? "btn-neutral" : "btn-neutral shell-pin-gate-back-wide")
      << "\" data-if=\"pin_gate_link_paste_mode\" data-event-click=\"pin_gate_cancel()\">" << ViewText("common.back")
      << "</button>";
  // On the link page Continue exists only once a reply was pasted: before that it was a dead end.
  out << "<button class=\"btn btn-primary\" data-if=\"!pin_gate_link_paste_mode || pin_gate_phrase_flow || "
         "pin_gate_payload_hidden\" data-event-click=\"pin_gate_submit()\">"
      << ViewText("common.continue") << "</button>";
  out << "</div>";
  // Back to the number pad: a PIN known to be digits, or a new PIN on a phone.
  out << "<button class=\"btn btn-ghost shell-pin-gate-link\" "
         "data-if=\"pin_gate_keypad_offered && !pin_gate_link_paste_mode && !pin_gate_waiting_device_unlock\" "
         "data-event-click=\"pin_gate_use_keypad()\">"
      << ViewText("pin.keypad_use_digits") << "</button>";
  // Face / fingerprint unlock on: a text PIN (or a pad switched to the field) can prompt again too.
  for (const char* kind : {"face", "touch", "fingerprint"}) {
    out << "<button class=\"btn btn-ghost shell-pin-gate-link\" data-if=\"pin_gate_biometric_key && "
           "pin_gate_biometric_kind == '"
        << kind << "' && !pin_gate_waiting_device_unlock\" data-event-click=\"pin_gate_biometric()\">"
        << ViewText(std::string("pin.biometric_link.") + kind) << "</button>";
  }
}

// Face / fingerprint unlock on (at-rest A014): the door opens like the phone's own lock screen -- the sensor's key
// (prompts again) and "Enter PIN"; the pad / field come only after that button.
void ShellLayoutRml::PinGateBiometricFirst(std::ostringstream& out) const {
  out << "<div class=\"shell-pin-bio\" data-if=\"!pin_gate_waiting_device_unlock\">";
  out << "<button class=\"shell-pin-bio-key\" data-event-click=\"pin_gate_biometric()\">"
         "<svg class=\"shell-pin-bio-icon\" data-if=\"pin_gate_biometric_kind == 'face'\" "
         "src=\"../icons/v2/face-id.svg\" width=\"64\" height=\"64\"></svg>"
         "<svg class=\"shell-pin-bio-icon\" data-if=\"pin_gate_biometric_kind != 'face'\" "
         "src=\"../icons/v2/fingerprint.svg\" width=\"64\" height=\"64\"></svg>"
         "</button>";
  out << "<button class=\"btn btn-secondary shell-pin-bio-pin\" data-event-click=\"pin_gate_use_pin()\">"
      << ViewText("pin.biometric_use_pin") << "</button>";
  out << "</div>";
}

// The number pad (phones, a digit PIN; DEV/PLAN-pin-gate-redesign.md B): a row of dots, 3 x 4 keys, no input element
// (no system keyboard). A full PIN submits itself; a new PIN's first entry goes on with "OK" (bottom left).
void ShellLayoutRml::PinGateKeypad(std::ostringstream& out) const {
  out << "<div class=\"shell-pin-pad\" data-if=\"!pin_gate_waiting_device_unlock\">";
  out << "<div class=\"shell-pin-dots\" data-class-shell-pin-dots--busy=\"pin_gate_keypad_busy\">";
  for (int i = 0; i < 8; ++i) {
    out << "<span class=\"shell-pin-dot\" data-if=\"pin_gate_keypad_slots > " << i
        << "\" data-class-shell-pin-dot--filled=\"pin_gate_keypad_filled > " << i << "\"></span>";
  }
  out << "</div>";
  out << "<div class=\"shell-pin-keys\">";
  for (int digit = 1; digit <= 9; ++digit) {
    out << "<button class=\"shell-pin-key\" data-event-click=\"pin_gate_key(" << digit << ")\">" << digit
        << "</button>";
  }
  out << "<button class=\"shell-pin-key shell-pin-key--plain shell-pin-key--word\" "
         "data-if=\"pin_gate_keypad_ok_shown\" "
         "data-event-click=\"pin_gate_ok()\">"
      << ViewText("pin.keypad_ok") << "</button>";
  // Face / fingerprint unlock on (unlock only, where no "OK" is due): its key prompts again.
  out << "<button class=\"shell-pin-key shell-pin-key--plain\" "
         "data-if=\"pin_gate_biometric_key && !pin_gate_keypad_ok_shown\" data-event-click=\"pin_gate_biometric()\">"
         "<svg class=\"shell-pin-key-icon\" data-if=\"pin_gate_biometric_kind == 'face'\" "
         "src=\"../icons/v2/face-id.svg\" width=\"28\" height=\"28\"></svg>"
         "<svg class=\"shell-pin-key-icon\" data-if=\"pin_gate_biometric_kind != 'face'\" "
         "src=\"../icons/v2/fingerprint.svg\" width=\"28\" height=\"28\"></svg>"
         "</button>";
  out << "<span class=\"shell-pin-key shell-pin-key--blank\" "
         "data-if=\"!pin_gate_keypad_ok_shown && !pin_gate_biometric_key\"></span>";
  out << "<button class=\"shell-pin-key\" data-event-click=\"pin_gate_key(0)\">0</button>";
  out << "<button class=\"shell-pin-key shell-pin-key--plain\" data-event-click=\"pin_gate_backspace()\">"
         "<svg class=\"shell-pin-key-icon\" src=\"../icons/v2/delete-left.svg\" width=\"28\" height=\"28\"></svg>"
         "</button>";
  out << "</div>";
  // Always there: any PIN can be typed in the field (a kind remembered wrongly still gets in).
  out << "<button class=\"btn btn-ghost shell-pin-gate-link\" data-event-click=\"pin_gate_use_text()\">"
         "{{pin_gate_keypad_text_label}}</button>";
  out << "<div class=\"shell-dialog-actions row\" data-if=\"pin_gate_create_mode || pin_gate_verify_mode || "
         "pin_gate_change_mode\">";
  out << "<button class=\"btn btn-secondary\" data-if=\"pin_gate_create_mode\" data-event-click=\"pin_gate_cancel()\">"
      << ViewText("pin.not_now") << "</button>";
  out << "<button class=\"btn btn-secondary\" data-if=\"pin_gate_verify_mode || pin_gate_change_mode\" "
         "data-event-click=\"pin_gate_cancel()\">"
      << ViewText("common.cancel") << "</button>";
  out << "</div>";
  out << "</div>";
}

std::string ShellLayoutRml::AiDrawer() const {
  if (state_.column_layout != ColumnLayout::Stacked || !state_.ai_drawer_open) {
    return {};
  }
  std::ostringstream out;
  // The compact class: the phone styles of the rows and the round buttons in the view apply.
  out << "<div class=\"shell-layer shell-layer-compact shell-drawer-layer\" data-model=\"window\">";
  out << "<div class=\"shell-scrim shell-drawer-scrim\" data-event-click=\"close_ai_drawer()\"></div>";
  // The edge shadow rides with the drawer; the view goes into the body (ShellHost::MountAiDrawer).
  // Its top bar and "you" row are frosted like the top bars when Transparency is on (colors.rcss.tmpl).
  out << "<div class=\"shell-drawer" << (ChromeFrostEnabled() ? " shell-drawer--frost" : "")
      << "\"><div class=\"shell-drawer-edge\"></div>";
  out << "<div class=\"shell-drawer-body\" id=\"shell-ai-drawer-mount\"></div></div>";
  out << "</div>";
  return out.str();
}

std::string ShellLayoutRml::StackBar() const {
  if (state_.column_layout != ColumnLayout::Stacked) {
    return {};
  }
  // The host clips the bar as it hides upward (shell-stack-bar--hidden, ShellNavBarScroll) and takes no touches:
  // only the bar's buttons do, so the page under it keeps its own.
  const bool frost =
      ShellInterruption::ResolveFrost(state_).top == CompactChromeFrostSurface::StackBar && ChromeFrostEnabled();
  std::ostringstream out;
  out << "<div class=\"shell-stack-bar-host shell-layer-compact\" id=\"shell-stack-bar-host\" data-model=\"window\">";
  out << "<div class=\"shell-stack-bar" << (frost ? " shell-stack-bar--frost" : "")
      << "\" id=\"shell-stack-bar\" data-class-shell-stack-bar--first=\"stack_first_page\" "
         "data-class-shell-stack-bar--collapsed=\"large_title_collapsed\">";
  // The bar's material and its fade, for every page of the stack (NV001): clear at rest, shown once content is under
  // the bar (shell-stack-bar--scrolled, ShellNavBarScroll from the top page's scroller), frosted only then.
  out << BarMaterial(frost);
  out << "<div class=\"bar-fade\"></div>";
  // The items of the page under the top one and of the top one (`<key>_bar` views, ShellHost::MountStackBarBlocks): the
  // two cross-fade as the pages slide; only the top one's buttons take touches.
  out << "<div class=\"shell-stack-block shell-stack-block--under\" id=\"shell-stack-block-under\"></div>";
  out << "<div class=\"shell-stack-block\" id=\"shell-stack-block\"></div>";
  out << "<button class=\"shell-stack-back shell-circle-btn\" id=\"shell-stack-back\" type=\"button\" "
         "data-if=\"stack_back_shown\" data-event-click=\"stack_back()\">"
         "<span class=\"shell-circle-btn-face\"><svg src=\"../icons/v2/back.svg\"></svg></span>"
         "</button>";
  // The top entry's title (on a tab's first page: its large title's, once that has scrolled away), and the one under
  // it, which shows only while a pop or a swipe back fades it in (NV004).
  out << "<p class=\"shell-stack-title\" id=\"shell-stack-title\">{{stack_title}}</p>";
  out << "<p class=\"shell-stack-title shell-stack-title--under\" "
         "id=\"shell-stack-title-under\">{{stack_title_under}}</p>";
  out << "</div></div>";
  return out.str();
}

std::string ShellLayoutRml::ShellRoot() const {
  std::ostringstream out;
  // The column's width class, for the views mounted in it (adaptive-layout DESIGN § 4): column--narrow when stacked,
  // column--wide when split, where the list column adds column--list (ExpandedBase). Beside it the input, a separate
  // axis: input--pointer on a computer, input--touch on a phone or a tablet.
  out << "<div class=\"shell-columns "
      << (state_.column_layout == ColumnLayout::Split ? "column--wide" : "column--narrow")
      << (state_.desktop_computer ? " input--pointer" : " input--touch") << "\" id=\"shell-columns\">";
  // The rail beside a stacked column (adaptive-layout AL003, a window of 600-763dp): the stack's layers are laid out in
  // a column of their own beside it; what is over the window (Overlays and the mounts below) stays over all of it.
  const bool rail_beside_stack = state_.rail && state_.column_layout == ColumnLayout::Stacked;
  if (rail_beside_stack) {
    out << "<div class=\"shell-nav-rail shell-nav-rail--beside-stack\" id=\"shell-nav-rail-mount\" "
           "data-model=\"window\"></div>";
    out << "<div class=\"shell-stacked-column\" id=\"shell-stacked-column\">";
  }
  if (state_.column_layout == ColumnLayout::Split) {
    out << ExpandedBase();
  } else {
    out << CompactBase();
  }
  // Filled by ShellHost::RemountAiDrawerNow (AiDrawer), so opening / closing the drawer never rebuilds this root.
  out << "<div id=\"shell-ai-drawer-host\" class=\"shell-drawer-host\"></div>";
  out << TransientLayer();
  out << StackBar();
  if (rail_beside_stack) {
    out << "</div>";
  }
  out << Overlays();
  // The dialog lives only in its mount below: SyncLayout fills the mount right after this root is
  // built, so an inline copy here would leave a second dialog that dialog_close never removes
  // (scan -> confirm: cancel left a dead OK button and a scrim over the whole app, 2026-10-28).
  // Overlay chrome mounts stay empty here; Remount* fills them (avoids full-shell remount).
  out << "<div id=\"shell-dialog-mount\" class=\"shell-overlay-chrome-mount "
         "shell-overlay-chrome-mount--dialog\"></div>";
  out << "<div id=\"shell-photo-mount\" class=\"shell-overlay-chrome-mount shell-overlay-chrome-mount--photo\"></div>";
  out << "<div id=\"shell-call-in-progress-mount\" class=\"shell-call-chrome-mount "
         "shell-call-chrome-mount--bar\"></div>";
  out << "<div id=\"shell-call-ring-mount\" class=\"shell-call-chrome-mount shell-call-chrome-mount--ring\"></div>";
  out << "<div id=\"shell-pin-gate-mount\" class=\"shell-overlay-chrome-mount shell-overlay-chrome-mount--pin\"></div>";
  // The "New account / I already have an account" sheet (AccountGate), under the name page it can lead to.
  out << "<div id=\"shell-account-mount\" class=\"shell-overlay-chrome-mount "
         "shell-overlay-chrome-mount--pin\"></div>";
  out << "<div id=\"shell-onboarding-mount\" class=\"shell-overlay-chrome-mount "
         "shell-overlay-chrome-mount--pin\"></div>";
  out << "</div>";
  return out.str();
}

} // namespace pp::dude::view
