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
- **nv2c built: the hidden tabs go (NV006, NV007).** Phones have no Contacts tab: `ContactsController::ShowContacts`
  pushes the Contacts list (key `contacts`) on the shown stack, over a chat too, with the stack's back; a window
  narrowed on the wide Contacts tab shows Chats with it pushed, and widened on it shows the tab again. Me is a plain
  tab with no back; only Home and Chats hold a chat (`ShellLayout::TabHoldsChats`), so a chat opened on Settings opens
  on Chats. `tab_before_hidden`, `hidden_tab_back`, `chat_under_hidden_tab` and `nav_bar_tab` are gone;
  `DismissTarget::HiddenTab` went. The Groups page is pushed once per stack (`top_page_key` in the
  snapshot), each kept with its id.
  - Visible: Contacts slides in over the page it is opened from and its back shows that page (a chat too); Settings
    has no back arrow to a chat; a chat opened from Settings opens on Chats. Settings keeps its fixed centred title
    and Contacts shows its title in the bar until nv3's large titles.
  - Hongwei 2026-12-17: Settings is a top-level tab, so its first page has no back at all: the system back is the
    platform's there as on AI and Chats, and the edge swipe to Chats went (`kSystemBackLeavesSettingsHome` removed).
- **nv3a built: the stack bar and its chevron (NV001, NV003).** One bar for the shown stack, drawn by the shell above
  the pages; its chevron shows while an entry is over the first page, stays put while pages slide, fades in and out
  with the first push and the pop back, and hides with the top page's bar on scroll. The chat, the pushed pages and
  the settings sections lost their own backs (the desktop's pushed page keeps its own).
  - Visible: the back no longer slides with its page; a tap on it now slides the page out as a swipe does (before it
    went at once).
  - Kept for nv5: the bar's material stays in each page; the chevron's glass is the opaque one everywhere (a settings
    section's back was the see-through one on a frosted bar).
- **nv3b built: the titles in the bar (NV004).** The bar's centred title is the top entry's; on a pop or a swipe back
  it cross-fades with the title of the entry under it as the pages slide. The owners answer for their entries' titles
  (`ShellHost::SetEntryTitles`), so a renamed person or a language change shows at once. The pushed pages' and the
  settings sections' own title rows went, and on the phone the large titles of Contacts, Groups and the blocked list.
  - Visible: the title stays put while pages slide and fades to the one under it on the way back.
- **nv3c built: first pages' large titles collapse into the bar (NV004, NV009).** Chats and Settings have a large
  title; once it has scrolled away the bar's title (the shell's `FirstPageTitle`) fades in, and it goes at once when
  the large title is back. Settings lost its always-shown title, Home its small titles and its 动态 large title, and the
  pages every small title row of their own (`pane-nav-title` is gone).
  - Visible: Settings opens with a large title; Home has no title; under a first entry the bar's title fades back in
    on a pop only if the large title was away.
- nv3 done.
- **nv4a built: the pages' items in the bar (§ 3).** Each page with bar items has a `<key>_bar` view the shell mounts
  into the stack bar: Home's menu and Edit Home, Chats' scan and compose, Contacts' add, a pick-one settings page's
  "?". The top page's and the under page's cross-fade with the slide; only the top's take touches. The AI drawer now
  sits above the bar.
  - Visible: the buttons stay put while pages slide and cross-fade to the next page's; the settings "?" is a bar button
    (24dp icon, 12dp from the edge, as the others).
  - Built differently from § 3's sketch: the block is a view of its own beside the page's (DESIGN § 3, "As built").
- **nv4b built: the chat's header in the bar.** `chat.rml`'s phone header (avatar, name, path line, call / Join, more,
  and the search and forward rows that take its place) moved whole into `chat_bar.rml`, with the AI conversation's
  new-conversation button that was the shell's. The overlay's chrome is its material only. The working-set sheet over
  the chat now sits above the bar (it dims it, as it dimmed the header), and a page pushed on the phone closes it; the
  chevron no longer hides for it.
  - Visible: the chat's name and buttons stay put as the chat slides in and out and cross-fade with the list's scan and
    compose; otherwise the same header.
- nv4 done.
- **nv5a built: one material, in the bar.** The stack bar draws the bar colour and its fade itself, the same on every
  page (Hongwei: unify colours that serve no different need): clear at rest, shown once content is under it (a first
  page's large title scrolled away, a page off its top, always over a chat), frosted only then. `ShellNavBarScroll`
  reads the top page and sets the bar's `--scrolled` and `--hidden`; the pages draw no bar of their own any more
  (Chats, Home, Settings, Contacts, the settings pages, every pushed page, the chat), and the hard-coded list of
  "titled" pushed pages went. One frost surface for the top bar on phones: `StackBar`.
  - Visible: the bar's colour fades in place on a push or pop instead of sliding with the page; Home's bar has the
    fade under it once scrolled, like the others; the round buttons in the bar are see-through glass on a frosted bar
    again (they were opaque since they moved into the bar).
- **nv5b built: the page says whether the tab bar shows (NV008).** `PaneSpec::hides_tab_bar` (Contacts, the people
  picker's group pages) and a chat hide it, and so does anything pushed on them; `ShellLayout::TabBarShown` replaces
  Settings' own rule (`SettingsTabBarShown` and its list of "settings family" pages).
  - Visible: Contacts pushed on Chats or Home has no tab bar (it had one drawn over it); a page pushed on Chats or Home
    (New chat, Groups…) now ends above the tab bar, as Settings' pages did, instead of running under it, and the
    keyboard hides the bar there; a page pushed on Settings other than a contact or the blocked list keeps the bar.
- nv5 done.
- **nv6 built: sheets with steps (§ 4).** The new-group picker's phone sheet has its own bar in place of the sheet's
  ✕: Cancel, the title, Next; on the name step the back (the sheet's grey disc) and Create group. The two steps slide
  like a push. No step stack in the shell: the picker's flow already takes the system back to the pick
  (DESIGN § 4, "As built"). Forward, call guests and the other sheets keep the ✕.
  - Visible: in New group / Make a group, Next and Create move from the bottom buttons to the top bar (iOS style), the
    ✕ becomes Cancel at the left, and the name step slides in from the right instead of replacing the list; the
    desktop is unchanged.
- **One bar colour, phone and desktop** (Hongwei: unify where the needs do not differ). The desktop chrome's own
  colour went; every bar uses `bg-chrome` / `bg-chrome-blur` / `bg-chrome-fade`, the phone's values.
  - Visible: on the desktop the title bar, rail, status bar and toolbar take the phone bars' grey.
- **Settings' sections and pages are pages** (2026-12-19, Hongwei: the capsule showed on a section, and the back
  under a minimised call). A section is a list pick (`settings_section`), a row's page is pushed over it
  (`settings_page`), and Storage's Manage and items pages are pushed over the section; the shell's popped notice puts
  each owner's view back. The `Section` entry, the local backs and their branches in the back, the swipe and the
  stack bar went; the stack holds a chat and pages only.
  - Visible: Settings' pages slide like every other page and their back is the stack's; on a phone Storage's Select
    and Cancel sit in the bar, and a back while selecting leaves the items page (Cancel ends the selection).
- **The tab bar is on each tab's first page only** (NV008 amended again, Hongwei 2026-12-19). `TabBarShown` is "no
  rail and nothing on the shown stack"; `PaneSpec::hides_tab_bar`, the secret-page switch and the bar drawn over a
  pushed page (`--over-page`) went.
  - Visible: a page pushed on Home or Chats (New chat, Groups, a contact…) has no tab bar and reaches the screen
    bottom; the list under it keeps its spacing, so it doesn't move while the page slides.
- nv6 done: every step of the plan is built. **Next:** CI on the pushed branch; Kenneth checks the look.

Before it: #1090 (pages instead of stacked sheets, `Motion` / `Slide`, the squeeze of the page under every push) and
#1097 (`RoundButtonPress`: a round button's quick tap shows its press before the action; kept, since a bar button can
still open something that covers it).
