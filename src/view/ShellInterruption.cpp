#include "view/ShellInterruption.h"

#include "view/ShellLayout.h"
#include "view/types/Names.h"

namespace pp::dude::view {

InterruptionKind ShellInterruption::Top(const ShellState& state) {
  if (state.pin_gate.active) {
    return InterruptionKind::PinGate;
  }
  if (state.call_ring.active) {
    return InterruptionKind::CallRing;
  }
  // The failure page kept with no call behind it is a page, not a call going on (its back is Try later: ShellHost).
  // A phone's call covers the app while its page is full screen; minimised to its chip it covers nothing, and the
  // page under it is the top (its back, its swipe, its bars: ShellBaseHide::ShouldHide is the same test). The wide
  // layout's call lives in its card and its chat's picture: it covers the window only while its picture fills it (no
  // chat beside it), and a dialog or a layer opened over that is the top.
  const bool call_covers =
      state.column_layout == ColumnLayout::Stacked
          ? state.call_in_progress.mode != CallChromeMode::Minimized
          : state.call_picture == CallPicture::FillWindow && !state.dialog.active && state.overlay_stack.empty();
  if (state.call_in_progress.active && !state.call_in_progress.failed_kept && call_covers) {
    return InterruptionKind::LiveSessionOn;
  }
  if (state.dialog.active) {
    return InterruptionKind::Dialog;
  }
  if (!state.overlay_stack.empty()) {
    return InterruptionKind::OverlayLayer;
  }
  if (ShellLayout::Stack(state).HasPages()) {
    return InterruptionKind::Transient;
  }
  if (state.column_layout == ColumnLayout::Stacked && state.auxiliary_open) {
    return InterruptionKind::AuxiliarySheet;
  }
  // A chat kept on another tab's stack is not here: only the shown stack's chat is on top.
  if (ShellLayout::ChatOpen(state)) {
    return InterruptionKind::CompactChatOverlay;
  }
  return InterruptionKind::None;
}

CompactChromeFrost ShellInterruption::ResolveFrost(const ShellState& state) {
  using Surface = CompactChromeFrostSurface;
  if (state.column_layout != ColumnLayout::Stacked) {
    // The wide layout: the conversation column's header strip and composer strip, the phone chat's top and bottom
    // positions, two blurs. Anything over the base (a pushed page, a sheet, a dialog, a call) leaves them solid.
    if (Top(state) == InterruptionKind::None) {
      return {.top = Surface::WidePaneHeader, .bottom = Surface::WideComposer};
    }
    return {};
  }
  switch (Top(state)) {
    case InterruptionKind::PinGate:
    case InterruptionKind::CallRing:
    case InterruptionKind::Dialog:
    case InterruptionKind::OverlayLayer:
      return {};
    case InterruptionKind::LiveSessionOn:
      // Compact call bar sits above chrome without a full-screen frost.
      return {};
    case InterruptionKind::Transient:
      // The stack bar is the top bar of every page of a stack; the tab bar the bottom one where it shows over the page.
      return {.top = Surface::StackBar, .bottom = ShellLayout::TabBarShown(state) ? Surface::BottomNav : Surface::None};
    case InterruptionKind::AuxiliarySheet:
      // The sheet covers the stack bar (z 34 over 32).
      return {.top = Surface::AuxiliarySheetChrome};
    case InterruptionKind::CompactChatOverlay:
      // The chat's header is the stack bar's: one blur. Its composer is a floating pill and two round buttons on a clear
      // bar (TODO #202): no bottom frost.
      return {.top = Surface::StackBar};
    case InterruptionKind::None:
      return {.top = Surface::StackBar, .bottom = ShellLayout::TabBarShown(state) ? Surface::BottomNav : Surface::None};
  }
  return {};
}

CompactChromeFrostSurface ShellInterruption::ResolveFrostSurface(const ShellState& state) {
  return ResolveFrost(state).top;
}

} // namespace pp::dude::view
