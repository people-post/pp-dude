# Nav stacks — design

Phones only (the compact layout). Decisions: [DECISIONS.md](DECISIONS.md).

## 1. Today

A push on a phone is one of three things, and each page draws its own bar:

| What is pushed | How (ShellHost) | Its bar |
|---|---|---|
| A chat over Chats or Home | the chat overlay (`compact_chat_open`, `OpenCompactChat` / `CloseCompactChat`) | `.shell-chat-overlay-chrome` (ShellLayoutRml) and `chat.rml`'s `.chat-header` |
| A contact, group info, the member list, the blocked list, New chat, Add contact, Groups… | the pushed-page stack (`transient_stack`, `PushTransient` / `PopTransient`), one layer for every tab | `.shell-transient-chrome` (ShellLayoutRml) plus the page's own title rows |
| A settings section, a page over it | settings' own state (`show_detail`, `security_page`) with `PushLocalBack` | `settings.rml`'s `.settings-detail-header` |

Contacts and Me are "hidden tabs" on phones: entered from elsewhere, with a back to the tab they came from
(`tab_before_hidden_`, `DismissTarget::HiddenTab`); a chat stays open under them. A tab switch clears the pushed pages,
the settings state and the chat (`ClearTabContext`).

Consequences: a back or a menu button leaves with its page (#1097 patches the press); the bar is copied across about
twenty views and three shell functions; the squeeze and the swipe back have a case per mechanism; one view has one model,
so each owner keeps its own snapshots of what a covered page showed.

## 2. The stack

`ShellState` holds one stack per tab (Home, Chats, Me). An entry is:

- its **route**: the view key and what it shows (a thread id; a contact id; a group id; a settings section and page;
  the people picker's mode and group);
- its **page description** (§ 3), read from the view;
- its id (what `PushTransient` returns today).

The stack's first entry is the tab's own page. Push, pop, pop-to and pop-all are the only operations, and every push
and pop runs one slide (`Slide::Push`) with the entry under it as the page under (the squeeze, the swipe back's
follower). The chat is an entry like any other: the chat overlay, the pushed-page layer and settings' local back go.

**Drawn:** the top entry, and the entry under it while a push, a pop or a swipe runs (and at rest, as #1090 does,
so a swipe can start at once). Nothing else of the stack is in the document.

**One view, one model, shown from the route (NV005).** When an entry comes on screen (pushed, uncovered by a pop, its
tab picked again, drawn under a swipe) its owner loads it from the route. The view keeps one model; a contact page
under a contact page is drawn from the route when it is uncovered, as `ContactsController`'s covered snapshots do now
per owner. The chat: the Chats stack's chat and the Home stack's AI chat are one chat model, so picking the other tab
opens that tab's chat in the model (as opening it from the list does). Drafts, scroll position and unread state are the
chat's already (thread store), not the view's.

**Tabs keep their stacks (NV002).** A tab switch shows the other tab's stack as it was; nothing is popped. What still
clears a stack: signing out, a profile switch, a layout switch to wide (§ 7); a call does to the stacks what it does
to the pages today (to check in nv2).

**Contacts (NV006)** is a page pushed on the current stack, its back the stack's back. **Settings from elsewhere
(NV007)** switches to Me and pushes the page there.

## 3. The bar

Each stack has one bar, drawn above its pages and below sheets, menus and the call chrome (z between the pages and 50).

- **Left:** the round chevron when the stack has more than one entry (NV003); on a first page, that page's own left
  item if it has one (Home's menu). It is the bar's, so it stays put through
  a push, a pop and a swipe; its press is seen (RoundButtonPress stays: a bar button can still open something over it).
- **Centre:** the top page's small title, or its own centre (the chat: avatar, name, status line, call state).
  On a stack's first page the small title shows only once its large title has scrolled under the bar (NV004).
- **Right:** the top page's buttons (Chats: scan, new; Home: edit; a chat: call and more; Contacts: add).
- **Material:** clear at rest, frosted with its fade once content runs under it; hidden while scrolled away from the
  top where the page asks for it (today's `nav-bar-*` and `chat-bar-hidden` models, now setting the bar).
  *As built (nv5a):* one material for every page (the phone bar colour, the one fade): `ShellNavBarScroll` reads the
  top page (`ShowTop`: a first page from its large title, a chat always, a page from its `nav-bar-scroll` scroller)
  and sets `shell-stack-bar--scrolled` and `--hidden`; the pages lost their bars (`pane-nav`, `nav-bar-bg`, the
  settings pages' header, the pushed pages' and the chat's chrome, `nc-bar`), and the frost surface is `StackBar`.

**What a page gives the bar.** A view carries a bar block next to its body:

```html
<div class="page-bar" data-model="chat">   <!-- mounted into the stack's bar, not the page -->
  <div class="page-bar-title">…</div>       <!-- or a custom centre -->
  <div class="page-bar-items">…buttons…</div>
</div>
```

The shell mounts the block into the bar and the body into the page slot, so the bar's buttons keep the page's data
model and handlers unchanged.

*As built (nv4a):* the block is a view of its own beside the page's, `<key>_bar.rml` (`ViewCatalog::BarKey`, as
`<key>_wide` is the wide layout's), with the block's root naming the page's data model. Taking a block out of the
page's file would need an RML parser in the shell; a file of its own needs none and reads the same. The block's parts
are `.stack-bar-left` (a first page's own left item), `.stack-bar-centre` (a custom centre) and `.stack-bar-items`. The page's description (C++ side, with the route) says: has a large
title, hides the tab bar (NV008), hides the bar on scroll, search / forward modes (the chat replaces its items).
*As built (nv5b):* `PaneSpec::hides_tab_bar` (Contacts, the people picker's group pages; a chat always), and
`ShellLayout::TabBarShown`: the bar shows over the shown stack unless an entry on it hides it, so nothing pushed over
such a page brings it back (as UIKit's `hidesBottomBarWhenPushed`). Where it shows over a pushed page it is drawn above
it and the page ends above it, on every tab (it was Settings' rule only).
*Since (NV008 amended again, 2026-12-19):* the bar shows on each tab's first page only, so `hides_tab_bar` and the bar
over a pushed page went; `TabBarShown` is "no rail and nothing on the shown stack".

**Motion.** A push cross-fades the bar's centre and right items (outgoing out, incoming in) along the push slide's
progress, and the chevron fades in on the first push; a pop runs it back; a swipe holds it at the finger's progress
(Slide gets the bar items as followers). Same time and curve as the push (`Motion::kPush`).

## 4. Sheets with steps

A sheet that has steps inside it (the people picker: choose people → name the group) is a small stack of its own with its own bar inside the sheet: Cancel / back on the
left, the step's title, Next / Done on the right. Sheets with one step keep their header row.

*As built (nv6):* the steps are the picker's, not a stack of the shell's: `FlowCoordinator` already takes the system
back from the name step to the pick (the picker's `begin_modal` step-back), so the shell keeps one layer per sheet.
`PaneSpec::own_bar` (set for a picker with steps, `PeoplePickerHasSteps`: the new-group pick, from a direct chat, a
group from a call) makes the shell leave out its ✕. `people_picker.rml` draws the bar (`.people-picker-bar`, shown in a
phone sheet only): Cancel or, on the name step, the back as the sheet's quiet disc; the step's title centred between
two sides of one width; the step's button (Next with its greyed state, then Create group). Both steps stay built and
slide on the step's class, as a push (the name step in from the right, the pick 30% left under it, 0.3s); the steps'
own title rows and buttons give way to the bar. The desktop panel is unchanged: each step keeps its title row and its
buttons, one step at a time. The other sheets keep the ✕.

## 5. What the person sees change

- Back and menu buttons stay put as pages slide; their press shows.
- Home has no title (NV009).
- Titles move into the bar: every pushed page has a small centred title (a contact's name, "Group info"…); the blocked
  list and Groups lose the large title in their content (NV004). Kenneth checks the look.
- Coming back to a tab shows where they were (NV002).
- Contacts slides in over the current tab and goes back to it (NV006); a hint that opens Settings goes to the Me tab
  (NV007).
- Otherwise the same pages, buttons and actions.

## 6. Page by page

Today's phone bars (survey of 2026-12-17) and where each item goes. "Bar" is the stack's bar; "block" is the view's
`page-bar` block (§ 3). Handlers keep their data model.

| Page (stack) | Left today | Centre today → bar | Right today → block | Notes |
|---|---|---|---|---|
| Home (Home, first) | menu → `open_ai_drawer()` (window) | small `nav.home` / `home.title`; large title only on the dynamic Home → none (NV009) | sliders → `home_edit_open()` (shell, dynamic Home only) | The menu is a left item of the first page (not a back). |
| Chats (Chats, first) | — | large `nav.sessions` with the link dot and text; small title when collapsed | scan → `open_scan_qr()` (window), compose → `open_new_session_menu()` (shell) | The bar passes touches through except its buttons, as now. |
| Me / Settings home (Me, first) | back to a chat under it (`hidden_tab_back`, only with a chat) | `settings.title` | — | The back goes (NV007). Gets the large title of a first page (NV004). |
| Settings section (Me) | `back_to_list()` | `{{selected_title}}` | — | Becomes an entry; back is the stack's. |
| Settings page over a section (Me) | `close_security_page()` | `{{security_page_title}}` | help → `ask_setting_help(…)` (choice pages) | Becomes an entry. A licence opens over it as a document page of its own (a Page entry, `DocumentPages`). |
| Contacts (pushed, NV006) | `hidden_tab_back()` | `nav.contacts` | plus → `on_add_contact_menu()` (contacts) | No longer a root: back is the stack's. |
| Chat (Chats or Home) | `compact_chat_back()` | custom centre: avatar, title (→ `open_peer_sheet()`), subtitle, path line | call / Join → `start_call()`, more → `open_thread_actions_menu()` (chat); AI chat: compose → `new_chat()` (shell) | Search mode and forward selection replace the centre and the right; the call bar sits under the bar; the bar hides on scroll except while searching. Today the shell's chrome and `chat.rml`'s header are joined by a negative margin: both become the bar (nv4b: `chat_bar.rml`). |
| New chat, Add contact (pushed) | `transient_back()` | `new_chat.title`, `contacts.add` (their own `.nc-bar`) | — | Add contact is a sheet in the wide layout. |
| Contact page, group info (pushed) | `transient_back()` | none → the contact's / group's name | — | Title is new (NV004). |
| Blocked people, Groups (pushed) | `transient_back()` | large title in the content → small title | — | Loses the large title (NV004). |
| Member list, Add members (pushed) | `transient_back()`; the name step's back is in the footer | the picker's `{{title}}` in a header restyled as a bar | — | Never hides on scroll today (no `nav-bar-scroll`). |
| Page sheets (one step) | — | the view's centred `.sheet-header` | the shell's ✕ (`close_layer`); Ask AI also "open in chat" | Unchanged (§ 4). The news reader's sheet title is empty (its title is in the body). |
| People picker as a sheet (new group, forward, call guests) | — | `{{title}}` | ✕ | Has steps (choose → name): § 4, nv6 (its own bar; forward and call guests keep the ✕). |
| AI drawer | close (left) | `ai_drawer.title` | — | Not a stack; unchanged. |
| Full-screen (scanner, photo, crop, picture send) | their own back / close | none / crop title / "n / N" | — | Not stacks; unchanged. |

Found on the way (fix with the step that touches them): the list of pushed pages with a titled bar is hard-coded in
`ShellLayoutRml::TransientPage` (gone in nv5a: no pushed page draws a bar on the phone); the recovery page's bar never
hides on scroll.

## 7. The wide layout

**Superseded** by [adaptive-layout](../adaptive-layout/) (AL002, 2026-12-18): every layout runs on these stacks; a
split column shows the first page on the left and the top page beside it, and a layout change keeps every stack. The
text below is what this project left as it was.

Unchanged: panes, the sidebar, the pane headers. The stacks exist in phone layout only. A switch from phone to wide
(a window widened, an iPad turned) maps the current tab's stack as today's switch does: its chat to the primary pane,
the other entries to the wide pushed-page layer, settings to the settings pane; other tabs' stacks are dropped. A switch
from wide to phone builds the current tab's stack from the panes (the primary chat pushed on Chats).

## 8. Risks

- **The chat's bar** is the richest: avatar, name, subtitle, call state and its bar hiding on scroll, search and forward
  modes, bound to the chat model; the call bar and banners sit where the header hides today.
- **Routes for every pushed page**: each owner must load its page from a route (some open from in-memory state today:
  a search result, a forward selection).
- **Keeping stacks** means more than one tab's state is alive: a chat that was left on Chats while the AI tab opens an
  AI chat shares the one chat model (§ 2).
- **Tests**: about 18 test files read today's bars or backs.
