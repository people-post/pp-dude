# Nav stacks — current state

2026-12-17: design accepted (NV001–NV009, Hongwei). Work is local commits on the branch, pushed at a milestone.

- **nv1 built.** `NavStack` (view/ShellTypes.h, NavStack.cpp): one per tab in `ShellState::nav_stacks`, entries Chat /
  Page / Section. `transient_stack`, `compact_chat_open`, `transient_active`, `ShellHost::local_back_stack_` and
  `ShellInterruption::DismissTop` (tests only) are gone; `tab_before_hidden` moved into `ShellState`.
  - Behaviour kept, except three fixes the one order brings: back and the swipe on a page pushed over a settings
    section close the page (the section went first before), a layer over a section closes before it; with a chat
    under Settings, the status bar strip takes Settings' colour and the tab bar remounts as on any other page.
  - Contacts as a push (NV006) moved to nv2, with the hidden tabs it removes.
- **Next: nv2** (routes, keeping stacks).

Before it: #1090 (pages instead of stacked sheets, `Motion` / `Slide`, the squeeze of the page under every push) and
#1097 (`RoundButtonPress`: a round button's quick tap shows its press before the action; kept, since a bar button can
still open something that covers it).
