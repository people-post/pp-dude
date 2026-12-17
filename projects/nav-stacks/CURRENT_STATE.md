# Nav stacks — current state

2026-12-17: design accepted (NV001–NV009, Hongwei). Work is local commits on the branch, pushed at a milestone.

- **nv1 built.** `NavStack` (view/ShellTypes.h, NavStack.cpp): one per tab in `ShellState::nav_stacks`, entries Chat /
  Page / Section. `transient_stack`, `compact_chat_open`, `transient_active`, `ShellHost::local_back_stack_` and
  `ShellInterruption::DismissTop` (tests only) are gone; `tab_before_hidden` moved into `ShellState`.
  - Behaviour kept, except three fixes the one order brings: back and the swipe on a page pushed over a settings
    section close the page (the section went first before), a layer over a section closes before it; with a chat
    under Settings, the status bar strip takes Settings' colour and the tab bar remounts as on any other page.
  - Contacts as a push (NV006) moved to nv2, with the hidden tabs it removes.
- **nv2a built.** A page's id is its route's key: owners keep what each page shows and refill the one model when the
  shell names a page shown again (`SetOnPageShown`); the chat entry keeps its thread.
- **nv2b built: phones keep each tab's stack (NV002).** A tab switch leaves the tab's chat, pages and sections; the
  picked tab's chat thread and pages come back into their models. `SelectNavTabToOpen` (a chat opened from elsewhere,
  a notification, a settings hint) shows a tab at its first page so the old chat is never shown first; Settings keeps
  its section (`keep_place`); group info waits on a tab left; a kept chat whose thread went shows the list. Wide
  layout unchanged; going wide drops the other tabs' stacks (design § 7).
  - Visible: coming back to a tab shows where it was left (a chat, a contact page, a settings section); the second
    tap on Settings also pops pages pushed from Settings.
  - Found on the way (not changed): on phones a chat counts as read while a pushed page covers it
    (`ChatPageShows` reads `compact_chat_open`), now also when its tab is picked again under a page.
- **Next: nv2c** — Contacts as a page pushed on the current stack (NV006), Me a plain tab with no back to a chat
  (NV007), the hidden tabs and `tab_before_hidden` go.

Before it: #1090 (pages instead of stacked sheets, `Motion` / `Slide`, the squeeze of the page under every push) and
#1097 (`RoundButtonPress`: a round button's quick tap shows its press before the action; kept, since a bar button can
still open something that covers it).
