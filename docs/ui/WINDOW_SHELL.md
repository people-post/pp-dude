# Window Shell

**Tier:** product / UI

The Window Shell is the container every screen lives in: one navigation model and one set of views for every window
size, the pieces adapting to the width they are given ([projects/adaptive-layout](../../projects/adaptive-layout/),
AL001–AL008).

## Subsystems

| Subsystem | Module | Role |
|-----------|--------|------|
| Layout | [`ShellLayout`](../../src/view/ShellLayout.h) | Pure width/mode/visibility math |
| Navigation | `ShellHost`, `ViewCatalog`, `FlowCoordinator` | Pane registry, overlays, multi-step flows, DOM sync |
| Interruption | `ShellInterruption` | Escape/back/scrim dismiss ordering |
| Feedback | `ShellFeedback` | Toast, banner, alert/confirm dialog |

Shared state lives in `ShellState` (`ShellTypes.h`). Demos call shell APIs; they do not mount shell DOM directly.

## Terms

The names for these pieces in talk, docs and code (Hongwei, 2026-12-18; adaptive-layout).

**The window**

| Name | Meaning | In code |
|---|---|---|
| Capsule layout | The tab capsule at the bottom; a window under 600dp | `ShellState::rail` false |
| Rail layout | Tabs on a 64dp rail on the left; a window of 600dp and more | `ShellState::rail` |
| Column | The area beside the rail or above the capsule, where a tab's pages show | `ShellState::column_width_dp` |

**A tab's pages**

| Name | Meaning |
|---|---|
| Stack | A tab's pages, from its root page up; every tab keeps its own |
| Root page | A tab's first page: the chats, the contacts, the settings home, the AI list |
| Top page | The page on top of the stack |
| Push / Back | Open a page onto the stack / return to the one under it |
| Split | A column of 700dp and more: the root page on the left, the top page beside it (`ColumnLayout::Split`) |
| Stacked | A column under 700dp: one page at a time, with back (`ColumnLayout::Stacked`) |
| List side / Detail side | The two sides of a split column |
| Empty detail | The detail side with nothing open |
| Stack bar | The bar over the top page: the back chevron, the title, the buttons. A split column also has the list side's bar |

**Over the window** (never in a stack)

| Name | Meaning |
|---|---|
| Layer | Anything over the window: a sheet, a card, a dialog, a menu, the call screens |
| Sheet | A task (Forward to, new chat) rising from the bottom, in the capsule layout |
| Card | The same task centred, in the rail layout |
| Action sheet | Options from the bottom, in the capsule layout |
| Menu | The same options at the pointer or the tap, in the rail layout |
| Row menu | A row's options on a right click |
| Drawer | Home's AI list sliding in from the left, when Home is stacked |
| Side panel | Ask AI beside the column |

**Pieces and looks**

| Name | Meaning |
|---|---|
| View | One screen piece, one file, for every width |
| Width class | The class the shell puts on a column for its views: narrow, wide or list side |
| Capsule look / Rail look | The window's chrome and what goes over it, by the display (AL008); never the device |
| Pointer / Touch | The kind of input; hover and the right click belong to the pointer, never to a width |
| Route | What a feature asks to open (a chat, a contact, a settings section, a page); the shell decides where it shows |

**Elsewhere in the UI**

| Name | Meaning |
|---|---|
| Plus card | The card from the composer's "+" ([INPUT.md](INPUT.md)) |
| Emoji keyboard | The in-app emoji panel standing in for the phone's emoji keyboard |
| Keyboard | The on-screen keyboard or the emoji keyboard, one at a time; it follows its page ([INPUT.md](INPUT.md) § The keyboard) |
| Frost | The blurred glass under bars and the plus card |
| Large title | A root page's big title, folding into its bar on scroll |
| Rubber band | A root page or a chat's transcript stretching back when pulled past its end, even when its content fits |
| Press | A round button's pressed look ([INPUT.md](INPUT.md)) |

## Widths

| Window | Top level | Tab's column |
|---|---|---|
| under 600dp | capsule at the bottom | stacked: one page at a time |
| 600–763dp | rail on the left (64dp) | stacked: one page at a time |
| 764dp and more | rail on the left | split: the list 280–480dp, the top page beside it |

- **The window decides only capsule or rail** (AL001; `ShellLayout::ApplyWindowWidth` → `ShellState::rail`).
- **The column decides split or stacked from its own width** (AL003): split from 700dp (`ShellLayout::kSplitFromDp`;
  `ShellState::column_layout`, `column_width_dp`). The column is the area beside the rail. The ask-AI side panel does
  not narrow it: beside a conversation too narrow for the panel, the panel is a drawer over the conversation
  (`ShellLayout::AskSideIsDrawer`).
- **Hysteresis:** both edges switch at once on the way down, and only 8dp past the edge on the way up.
- Every phone is the capsule. An iPad mini in portrait (744dp) is the rail with a stacked column; other iPads in
  portrait (820dp and up) are the rail and split. A desktop window narrowed drops the list at 763dp, then turns into the
  capsule under 600dp. The window is never smaller than 375x500 pt.

## One stack, two presentations

Every tab is a `NavStack`: its first page (the list), then what was opened from it. The routes and the stacks are the
same in every layout (AL002); only what the column shows differs.

- **Stacked:** the top page fills the column under the stack bar, with back (the chevron, a swipe from the edge).
  `ShellLayoutRml::ShellRoot` builds the capsule's layout, or the rail beside `#shell-stacked-column`, which holds the
  stack's layers; the slides and the swipe back measure the column, not the window.
- **Split:** the first page stays on the left with its own bar, never a back; the top page is on the right
  (`ShellLayout::ColumnKey`: the chat, a pushed page in `ShellLayoutRml::ColumnPage` with its back, the settings
  section, else Home's first page or the empty state). A list's pick replaces everything above the list; a page opened
  from the detail pushes onto it, and opens in the detail column (AL004), never over the rail and the list.
- **Crossing an edge keeps every stack,** and so does a tab switch, in every layout.

| Tab | First page (the list) | Opened from it |
|---|---|---|
| Home | the AI conversations | an AI chat. Split, under no chat, the Home page (logo, field, chips) shows in the detail column. Stacked, the Home page is the first page and the AI conversations are its drawer |
| Chats | the chats | a chat, then what a chat opens (group info, a contact, a picture's page) |
| Contacts (rail only) | the contacts | a contact. The capsule's Contacts is a page pushed on the current stack (`ShowContacts`; the shell maps one onto the other when the rail comes or goes) |
| Me | the settings home | a section, then its pages |

**Routes** (AL006). A feature asks for a place, never a layout (`ShellNavigationPorts`): `open_chat(thread, tab)`,
`show_page(spec)` (a list's pick: a contact, a settings section), `push_page(spec)` (a page over what shows: a
settings section's page) and `open_contacts()`. The shell puts it on the right stack and shows it as its column allows. What features
need to know of the layout they read from the snapshot as facts (`chat_shows`, `side_panel_fits`,
`home_shows_widgets`, `TabShown`, `PageShows`, `touch_platform`).

**Layers are not pages:** sheets, cards, dialogs, menus, the picture viewer, the call layers and the ask-AI side
panel. They follow the top level (AL008): with the capsule a task is a page sheet from the bottom and options an action
sheet; with the rail the task is the centred card (`PaneSpec::modal`; a sheet asked without it is the shell's framed
panel) and the options a menu.

## Views and looks

- **One view per piece** (AL005): no `_wide` copies. A view tells widths apart by the class the shell puts on the
  root it mounts in, `#shell-columns`: `column--narrow` (stacked) or `column--wide` (split; the list adds
  `column--list`). A size or look that differs is a rule under the class (components.rcss); a part whose place differs
  is written twice and `.only-narrow` / `.only-wide` show one. The rules name the root by its id so no class-only rule
  outweighs them. A part written twice never carries an id.
- **The stack bar is one bar.** A page's bar items are its `<key>_bar` view (`ViewCatalog::BarKey`): the stack bar
  mounts the top page's when stacked; in a split a page with a header strip (the chat, `#pane-bar-<key>`) has it there.
- **The look follows the display and the input, never the device** (AL008):
  - the display: the root is `shell-body--capsule` or `shell-body--rail` (window_shell.rml, from `rail`). rail.rcss
    holds the rail's look; every selector in it starts with `.shell-body--rail`;
  - the input: `input--touch` / `input--pointer` on `#shell-columns`, with `.only-touch` / `.only-pointer` for parts
    that differ: hover, the right click, density, scrollbars. The message hover bar and the contacts row's hover
    buttons are the pointer's in any layout; a row menu opens on a right click, never on a touch's long press, unless
    its owner offers one for touch. It comes from being on a computer until the input is
    detected.
  - What the device can or cannot do is not a look: the camera, the clipboard, the window's frame and corners.

## Tab stacks

**Each tab has a stack** (`ShellState::nav_stacks`, one `NavStack` per `NavTab`, read through `ShellLayout::Stack` / `StackOf`; [projects/nav-stacks](../../projects/nav-stacks/README.md)). It holds what is pushed over the tab's page in the order it was opened: the phone's chat (`NavEntryKind::Chat`, always first, under any page), and the pushed pages (`Page`, `PushTransient`; a settings section and its pages are pages too). Back takes the top entry off, whatever its kind; the page under a pushed page is the page entry under it, else the chat, else the tab's page. `ShellLayout::ChatOpen` is the shown tab's chat.

**Tab switch** (`SelectNavTab`). **Every tab keeps its stack**, in every layout (projects/nav-stacks NV002, adaptive-layout AL002): only what belongs to the page on screen goes (`LeaveShownPage`: auxiliary, a pending back, the gestures, the AI drawer); the picked tab's stack shows as it was left, its chat's thread back in the chat model (`SetOnCompactChatShownAgain`) and its pages back in their views' models (`SetOnPageShown`). A second pick of AI in a split empties Home's stack. A chat or settings section about to open from elsewhere uses `SelectNavTabToOpen(tab)` (port `select_nav_tab_to_open`): the tab shows at its first page (pages popped with their owners told, another tab's chat closed without showing it first), so what opens goes over the tab's own page. `ClearTabContext` is only the profile reset's (each page's owner is told it went). A layout change keeps every stack; the shell maps the rail's Contacts tab onto the capsule's contacts page and back.

### The capsule's tabs (DEV/PLAN-minimal-nav.md A)

The phone bar shows **three segments, each an icon over its word** (Hongwei 2026-12-17: `nav.home` "Home" with `tab-home`, `nav.sessions` "Chats" with `tab-chats`, `nav.me` "Me" with `tab-me`; 22dp outline icons, 10dp words, grey; the chosen segment's icon filled (`tab-*-fill`) and icon and word in the accent blue, its word bold and the pill under it; the Chats unread count at its icon's top right) in a 56dp glass capsule in the 66dp band (`.shell-nav-rail--capsule`). The desktop rail uses the same words and the same house for Home. Me (Settings) is a plain tab with its own stack. The tab bar shows on each tab's first page only (projects/nav-stacks NV008 amended, Hongwei 2026-12-19; `ShellLayout::TabBarShown`): a chat or any page pushed on the shown stack hides it, on every tab. It is also entered from an avatar (`open_settings_from_avatar()`) or the AI's "open settings". **Phones have no Contacts tab** (projects/nav-stacks NV006): `ContactsController::ShowContacts()` pushes the Contacts list (page key `contacts`) on the shown stack, over a chat too, and its back is the stack's; an invite link or a scanned code (`ContactsController::OfferInvite`) opens it that way. `select_nav_tab(Contacts)` does nothing on phones. Only Home and Chats hold a chat (`ShellLayout::TabHoldsChats`): a chat opened while Settings shows opens on Chats. The rail has four tabs (AL007); a window narrowed past 600dp on its Contacts tab shows Chats with the Contacts page pushed, and widened on that page shows the tab again (the shell maps them, `ShellLayout::ContactsTabShown`).

The words sit in a **floating glass capsule** (`nav_rail.rml`, compact branch): 56dp high, 92% of the width up to 330dp, 2dp from the top of the bar's 66dp band and 8dp from its bottom, so it floats a little above the home indicator (`compact_nav_height_dp`, which the page insets and `.tab-bar-clear` count on); each segment is 48dp, 6dp above its icon and below its word (Hongwei 2026-12-17). Outside Home the band itself is clear and has no fade: Chats and Settings run under it (a pushed page has no bar and reaches the screen bottom; the list under it keeps its room, so it doesn't move while the page slides), and the capsule carries the material, the same glass as the round buttons (`x-glass-*`: opaque, or a fixed see-through tint plus blur when the bar is the frosted one). The material is a child of its own (`.shell-nav-capsule-material`) because the engine draws no backdrop blur on an element with children. On Home the band, down over the home indicator, is the dock's colour (`shell-bottom-chrome--home`, `x-dock`), one opaque area with the composer and no seam. On Me the page ends above the home indicator, so the band over the indicator (`#shell-home-indicator-strip`, `--me`) is the grouped page's colour, not the body's. The chosen word has one pill under it (`#shell-nav-pill`), the capsule's, not each word's, so it can slide. The shell DOM is rebuilt on every tab switch and on many other changes, so the pill's motion is not a CSS transition on one element: `view/shell/TabPillMotion` keeps where the pill is and how big as a function of time, and `view/shell/TabPill` writes that pose onto whichever pill the bar has now (inline `left`, `width`, `transform`; `ShellHost::PlaceTabPill` after each mount, `TickTabPill` each frame while it moves). Its place is the chosen segment's share of the track, found by the segments' `tab` attribute, so there is no rule per segment. A newly chosen segment is slid to from wherever the pill is (`Motion::kTabSlide`, 0.28 s), also mid-slide and through any rebuild (Hongwei 2026-12-17: Me → Chats used to slide in from Home). A tap on the chosen segment swells the pill like a pressed round button (`TabPillMotion::kPressScale` over `Motion::kPress`, then back over twice that; `ShellHost::OnNavTabClicked`), and the swell goes on through the rebuild the tap asks for.

| Tab | In the phone bar | Tab bar shown | Entered by | Back from its first page |
|-----|------------------|---------------|------------|-------------------------|
| Home (AI) | yes | on its first page only (hidden while the keyboard / emoji panel is up: `tab_bar_hidden`) | the bar | the platform's (minimise) |
| Sessions (Chats) | yes | on its first page only | the bar | the platform's (minimise) |
| Me (Settings) | yes | on its first page only | the bar, avatar, `select_nav_tab(Me)` from code | the platform's (minimise) |
| Contacts (rail only) | no: a pushed page (`ShowContacts`) | no (a pushed page) | invite link, `ShowContacts()` from code | the stack's: the page under it |

- `ShellLayout::CompactTabBarDp` is 48 where the bar shows (`TabBarShown`) and 0 elsewhere; the shell emits `#shell-bottom-chrome` only then, and the bottom surface is the tab bar (`CompactBottomSurface::TabBar`: the keyboard hides it), else a chat's composer, else the page itself reaching the screen bottom. Under the AI drawer's scrim it stays.
- Settings' first page has no back (NV007) and a large title, like Chats' (NV004; *The stack bar*).
- Whenever a tab's chat shows again (its tab picked again, NV002) `SetOnCompactChatShownAgain(thread_id)` fires: `ChatController::OnCompactChatShownAgain` opens that thread again in the one chat model (the list shows instead when it is gone), reads it (what arrived meanwhile was counted unread), refreshes it and scrolls to its newest message.
- Settings keeps its section and page with Me's stack (`SettingsController::OnNavTabActivated(keep_place)`); a second tap on Settings goes back to its home from any page or section. The recovery phrase never stays shown behind another tab (`OnMeSurfaceClosed`). A hint that opens a settings section from elsewhere opens Me at its first page (NV007).
- A second tap on AI while the AI page shows with nothing over it opens the AI drawer (below).

### AI drawer (Home stacked; DEV/PLAN-minimal-nav.md B / C)

Home's AI conversation list, when Home is stacked, is a drawer that slides in from the left over the AI page (Home): 86% wide, full height, a scrim over the rest (the tab bar stays under it, not tappable), a soft shadow on its right edge. `ShellLayoutRml::AiDrawer()` draws its layer into `#shell-ai-drawer-host` (z 28: above the tab bar and the chat overlay, under pushed pages, the call bar and dialogs); `ShellHost::MountAiDrawer` mounts `views/ai_list.rml` (key `ai_list`, the same view a split window shows as Home's list column) into `#shell-ai-drawer-mount`. Opening and closing remount only that host, on the next UI turn (`RemountAiDrawer`); a full `SyncLayout` draws it again while it is open. The view in the drawer: ✕, the title `ai_drawer.title` and the search, the AI rows in `#ai-list-sessions` (swipe actions and the archived entry), and the count line in the bottom strip.

| | |
|---|---|
| **Open** | the ☰ round button in the AI page's bar (`open_ai_drawer()`, minimal and 动态 page alike); a second tap on AI on the bare AI page; a rightward drag across the AI page's minimal block (`#home-landing`, `ShellDrawerOpenGesture`): more than 60dp right and more sideways than up or down, not from the composer, the chips or a field, only while the AI page shows with nothing over it. Opening first lets go of the composer (focus, keyboard and emoji panel down, the keyboard's inset dropped). Never on the desktop. |
| **Close** | ✕ or a tap on the scrim: it slides out first (`DismissTarget::AiDrawer`, see *Motion*). A picked conversation (`select_thread` → the chat overlay opens over the AI page, which closes the drawer) and the system back close it at once. No drag-to-close (it would fight the rows' swipes). |
| **Reset** (`ai_drawer_open` → false) | any `SelectNavTab` (`SelectNavTabToOpen` too), the column becoming split, a ring or the call screen (not the minimised chip), opening a chat, any `PushTransient` / `PushLayer`. |
| **Row swipes** | `SessionSwipeGesture` attached to `#ai-list-sessions` once per mount (`drawer_session_swipe_`, apart from the nav page's `session_swipe_`); released at once when the drawer closes (inside the click that closed it), its DOM on the next UI turn. |
| **Back key** | Android back / Escape: a menu, popover, dialog or the PIN gate over the drawer close first; then the drawer, and nothing else; then the rest of the order below. |

The AI conversation's own bar (the stacked chat, an AI thread: `thread_is_ai` in the chat model) has a ✎ round button on the right → `new_chat()`.

**Me / account settings** is a normal tab in every layout, its first page the settings home (`settings.rml`). A
section is a page picked in its list (`settings_section.rml`, the section's rows mounted in `#settings-section-mount`),
and a row in it pushes the settings page over it (`settings_page.rml`), as Storage pushes its Manage and items pages
(`storage_manage.rml`, `storage_items.rml`): pushed pages like any other, over the home stacked, in the detail column
split, with the stack's back and swipe. There is no account sheet.

**Scan QR code** is a direct action in the Chats list's bar (`sidebar_bar.rml`) and the contacts list's header
(`open_scan_qr()`). It opens a transient scan surface without switching tabs; [SCANNING.md](SCANNING.md) owns the
decoded-contact behavior.

The auxiliary pane is evolving from a reply mirror into a **working set** for browsable/actionable AI output (lists, forms, tables). See [WORKING_SET_PANEL.md](WORKING_SET_PANEL.md) for the implementation plan.

### Resizable / collapsible panes (split only)

In a split column a splitter (`#shell-pane-splitter`, 6dp hit area straddling the secondary pane's border) sits between the secondary and primary panes. A stacked column never emits it and ignores the stored values; the nav rail is not collapsible.

- **Resize:** drag the splitter (`ShellSplitterDrag`: mousedown on the handle plus document-level mousemove/mouseup). During the drag only the pane's inline `flex` is set (`0 1 <N>dp`; the pane may shrink to its 200dp `min-width` so the primary pane keeps room in a narrow window), with no shell remount. Width is `start width + Δmouse_x / dp ratio`, clamped to 200–480 dp (`ShellLayout::ClampSidebarWidthDp`). On mouseup `ShellState::sidebar_width_dp` is updated and persisted. `ShellLayoutRml::ExpandedBase` emits the same inline `flex`, so re-serialization keeps the width.
- **Collapse:** a chevron button at the bottom of the nav rail (`toggle_sidebar()`, shown in a split column on tabs with a secondary pane) flips `sidebar_collapsed` and remounts; the pane stays in the DOM with `display: none` (pane bodies keep mounted) and no splitter is emitted. The same button, now pointing right, expands it; so does a nav-rail click on any tab that has a secondary pane, including the active tab (`ShellLayout::SidebarCollapsedAfterNavSelect`). Programmatic `SelectNavTab` does not change the flag. Home has no secondary pane and is unaffected.
- **Persistence:** `ProfilePreferences::sidebar_width_dp` (default 240) and `sidebar_collapsed` (default false) in `preferences.json`; `Application` wires `ShellHost::SetSidebarPrefs` / `SetOnSidebarChanged`. See [contracts/DATA_LAYOUT.md](../contracts/DATA_LAYOUT.md).

- **Auxiliary pane resize:** while the auxiliary pane is open a second splitter (`#shell-aux-splitter`, same 6dp straddling trick) sits on the pane's LEFT edge. It uses the same `ShellSplitterDrag` with `Edge::Left` (dragging left widens: width is `start width - Δmouse_x / dp ratio`) and its own clamp, 280–640 dp (`ShellLayout::ClampAuxiliaryWidthDp`); the pane may shrink to its 280dp `min-width`. `ShellLayoutRml::ExpandedBase` emits the splitter before the pane and the pane with inline `flex: 0 1 <N>dp`. No collapse (the pane has a close button). A stacked column shows the auxiliary pane as a sheet and gets neither splitter nor inline style. Persisted as `ProfilePreferences::auxiliary_width_dp` (default 320) via `ShellHost::SetAuxiliaryWidthPref` / `SetOnAuxiliaryWidthChanged`.

### Ask-AI side panel (split only, step 3 of `DEV/DESIGN-desktop-ui.md`)

A split column's top bar of an open chat with people has an **Ask AI** button (`chat_bar.rml`, `.only-wide`, between search and More; `show_ask_ai_side` / `ask_ai_side_open` in the chat model; the phone's bar has none, its ask-AI stays in "More"). It toggles the one `AskAiPanel` (`views/ask_ai.rml`, entry `AskAiEntry::Side`) in a slot to the RIGHT of the conversation: `#shell-ask-side` (drawn by `ShellLayoutRml::AskSideSlot` whenever the primary pane is `chat`, hidden until `ask_side_open`), 340dp wide, the view mounted into `#shell-ask-side-mount` while open. `ChatController::AskAiPushSheet` routes the panel's `ask_ai_side` spec to `ShellHost::OpenAskSide` (not a layer).

- **Beside or drawer:** the panel sits beside the conversation while the conversation would keep **420dp** (`ShellLayout::AskSideIsDrawer`; the room is the row less the nav rail and any auxiliary pane, less the list column's 280dp floor, less 340), so with the list at its floor the boundary window is 1104dp. Otherwise it is a drawer over the CONVERSATION column only: its right edge is the conversation's right edge (an open contact-detail pane stays uncovered), it starts below the 64dp header strip (so the Ask AI button stays reachable) and ends at the top of the composer strip (so Send stays clear); `ShellHost::ApplyAskSideDrawerEdges` measures both and sets the drawer's inline `right` / `bottom` each frame. The conversation is not squeezed and closing restores it. `ShellHost::ApplyAskSideFit` decides once per frame (`NotifyFrameEnd`) from the row's laid-out width, which the choice itself never changes, and switches by **class only** (`shell-ask-side--drawer`): no remount. Opening decides at the boundary itself; once shown, a drawer goes beside only 8dp past the boundary (`kAskSideHysteresisDp`), so ±1dp of jitter never flaps it.
- **Escape** closes it after a dialog, a layer or a pushed page and before the rest (`HandleDismiss`). Opening focuses its input; closing returns the focus to the chat composer only when the USER closed it (its X, Escape, the top bar button) while a chat shows (`CloseAskSide(by_user)`); a layout switch, moving into an AI chat and "Open in AI chat" leave focus alone. Switching chats keeps it open (it is the general assistant, the desktop counterpart of the phone's floating dot: each open starts a NEW AI conversation, made by the first question; it is independent of the open chat); an AI chat has no button and closes it; leaving the chat pane (Home, Contacts, Settings) closes it too (`CloseAskSideWhenNoChat`; it is not restored when a chat shows again) and its owner hears it closed, so its conversation's answers raise their unread mark again; a stacked column closes it (it has the sheet). The top bar button is in every chat with people, a group included; the phone's group "More" menu has no Ask AI.
- **Privacy:** a request from the panel carries only what was typed into it, in the panel's own AI conversation. Nothing of the open chat (messages, title, participants) can reach it; the message menu's "Ask AI" (which quotes one message) keeps the phone's composer path and never opens the panel. Tests: `ask_ai_panel_test.cpp` (`AskAiSidePanelTest`), `ask_ai_side_layout_test.cpp`.

**Team UI review mock:** open [`shell_layout_review.html`](shell_layout_review.html) in a browser for side-by-side page compositions from before the adaptive layout (static HTML facsimile of the RML shell — not a live render; split and stacked).

## Interruption priority (high → low)

1. Dialog (alert/confirm)
2. Overlay layer (`push_layer`)
3. The shown tab's stack, top entry first: a pushed page (`DismissTarget::Transient`)
4. Auxiliary sheet (stacked, over the chat)
5. The stacked chat overlay (the stack's first entry)
6. Base panes

The stacked column's z-index must match this order so sheets are not painted under the chat overlay: chat `25`, auxiliary scrim/sheet `26`/`27`, transient `30` (see `assets/themes/components.rcss`).

Escape (priority 110) calls `ShellHost::HandleDismiss()` before app quit (priority 100). Toasts and banners are informational and not in the dismiss stack.

## Presentation taxonomy

Choose the lightest primitive that fits the user task:

| Style | API | Use when | Examples |
|-------|-----|----------|----------|
| **Routes** | `open_chat`, `show_page`, `push_page` / `PopTransient` (`ShellNavigationPorts`) | User stays in a tab; back returns within that tab | Sessions→chat, Contacts→detail, Blocked people |
| **Bottom chrome** | `SetBottomChrome` / `ClearBottomChrome` | IME-replacement bottom panel: remount-only, no scrim, the latched IME height | The phone's emoji keyboard (INPUT.md § Emoji) |
| **Modal flow** | `PushLayer` + `FlowCoordinator` | Task blocks the app until finished; may have multiple in-overlay steps | New conversation / group create (`PeoplePickerController`); emoji **React** / the rail's Insert overlay |
| **Atomic feedback** | `ShellFeedback` dialog/toast | One-shot confirm/rename/prompt with no surrounding flow | Delete confirm, rename thread |

`PaneSpec.return_focus_id` (optional): when set, `PushLayer` restores that element on close instead of the live focus target (e.g. the rail's emoji Insert → `#draft-input`).

Bottom chrome mounts into `#shell-emoji-keyboard-mount` (sibling of `#shell-root`), lifts `#shell-root` by panel height, pads its bottom by the keyboard-free inset (the home indicator), and dismisses via Back/Escape (`HandleDismiss`) or the field's emoji key (a keyboard key while the emoji keyboard is up, `.shell-body--emoji-keyboard`) — not a dimming scrim. Open/close remounts that mount only (same deferral rule as call chrome); it does not `SyncLayout` the shell tree.

**Do not** stack `ShellFeedback::ShowPrompt` on top of an active `PushLayer` flow. Keep wizard steps in the same overlay (or push a dedicated step view on the overlay stack).

### DOM sync: DirtyWindow vs SyncLayout

`SyncLayout` remounts the shell DOM (`SerializeShellRoot` + pane bodies). Use it only for **structural** changes. Binding updates must not remount. Prefer domain dirty helpers over grab-bag `DirtyWindow()`.

| Need | API |
|------|-----|
| Nav / badges / auxiliary bindings | `DirtyNavChrome()` |
| Banner / toast / dialog bindings | `DirtyFeedback()` |
| PIN gate / unlock_in_progress / startup cover | `DirtyPinGate()` |
| Activity / statusbar / titlebar / fonts | `DirtyStatusChrome()` |
| Full refresh after shell remount | `DirtyWindow()` (calls all domains; used by `SyncLayout`) |
| Shell tree change (nav, panes, overlays, layout mode) | `RequestSyncLayout(reason)` |
| Dialog open / close | `RemountDialogChrome()` (not full `SyncLayout`) |
| PIN gate show / dismiss / mode change | `RemountPinGateChrome()` (not full `SyncLayout`) |
| Call chrome labels / icons / meters (layer already mounted) | `apply_chrome_update(DirtyOnly)` → `DirtyCallChrome()` |
| Call ring / in-call layer appear or disappear | `apply_chrome_update(Remount)` → `RemountCallChrome()` (not full `SyncLayout`) |
| Periodic poll / tick | Reconcile state only; remount **iff** structure changed; dirty only when bindings changed |

Do **not** pair `RequestSyncLayout` with an extra domain dirty — `SyncLayout` already calls `DirtyWindow()`.

### Surface vs shell projection

Presenters push a **surface snapshot** upward (`*SurfaceNotifyPorts`). An **app-owned bridge** (`ContactsShellBridge` / `ChatShellBridge` / `PeoplePickerShellBridge`) knows both the snapshot and `ShellHost`: it projects → classifies → applies `DirtyNav` / `SyncLayout` via `ShellChromeApplyPorts`. Controllers must not call grab-bag nav dirty. Toast/banner use `ShellFeedbackPorts` (already `DirtyFeedback`).

Call chrome stays special-cased (`CallController` + `CallChromeSync`). See [SHELL_CHROME_PROJECTION.md](../architecture/SHELL_CHROME_PROJECTION.md).

Call ring / in-call overlays live in `#shell-call-ring-mount` / `#shell-call-in-progress-mount`. `CallController` classifies changes and notifies ShellHost via `apply_chrome_update` — it does **not** call grab-bag `DirtyWindow`. Show/hide remounts **only those mounts** via `RemountCallChrome` — never remount the full shell tree for call chrome (that destroyed chat panes and broke Accept hit-testing on Samsung). Control *presence* (stage / retry / invite / speaker button / roster), **chrome mode** (the phone's full page / Minimized chip — V031; a split column ignores the mode) and the **Immersive spotlight** (who, fill / fit — [V059](../../projects/call-screen/DECISIONS.md#v059--spotlight-one-person-in-immersive)) also remount. In Immersive a tap on a card spotlights that person: their card fills the call area (`call_in_progress_spotlight_rows`, drawn `fit="fill"`), the others line up in a strip (`call_in_progress_strip_rows`; a tap spotlights them), and a grid button goes back; a 1:1 call opens with the peer spotlit (a double tap toggles `fit`), a group call shows the grid until someone is tapped — it never follows the active speaker ([V070](https://github.com/people-post/pp-cpp-comms/blob/main/projects/p2p-av-calls/DECISIONS.md)); whoever speaks only gets the lit border (`CallActiveSpeaker`, `row.speaking`, on the phone tiles and the desktop cards). In a **group** call a tap on the spotlit card returns to the grid, as do Escape / system back (`ShellHost::HandleDismiss`: an open dialog first, then the spotlight, then the usual back), and fill / fit is a small corner button beside the card (`call_spotlight_fit()`; a card cannot take both a single and a double tap). In a split column the peer tiles (the 1:1 picture, the grid, the spotlit card, the strip) are drawn `fit="auto"` until the user chooses: each frame's shape decides (`CallVideoFitFills`: a portrait frame, or one that covering would crop by more than 15%, is shown whole; otherwise it covers), so a phone turned mid-call switches with nothing rebuilt; the first toggle chooses the opposite of what the tile shows (`ShellHost::CallSpotlightFit` → `spotlight_choose_fill`), later ones toggle. The phone's pages keep `fill` / `fit`. (`ResolveCallSpotlight`) Mute / speaker / camera icon toggles use `DirtyCallChrome` + single SVG `data-attr-src` (and `--on` class) — not remount/bake, and not dual `data-if` SVGs. Meter/pulse/elapsed ticks use `DirtyCallChrome` only. After each in-call remount on the phone, `ShellCallChromeGesture` re-attaches to `#shell-call-chrome-root` (or the minimized chip); a split column's card and picture have keys only, no gestures.

**The split column's incoming-call card.** In a split column a ring is a card, not a centred dialog: `CallRingRml` returns `CallRingCardRml` (fixed height `kCallCardConnectingHeightDp` — the same tall card as the in-call card before connect, so answering moves nothing: our avatar, the path with the phone's travelling dot running from the caller to us (`call-phone-spark-in`), theirs (a group: its picture alone), the name, the line (`call_ring_media` / the conflict hint / the group's inviter line) and the phone ring page's three steps, the current one marked (`call_ring_step1..3`, `_step2_current`, `_step3_done`; the guest notice or the price take the steps' place); no pulsing ring, the phone's ring page has none. One constant markup — every change is a bound value, so `ShellHost::MountRingCard` leaves a card that is already in place alone and a press and its release always land on the same key). It goes into the **call slot** of the current main pane — `#pane-call-slot-<key>`: `chat.rml` carries its own under its header strip (`.only-wide`), `ShellLayoutRml::PaneSlot` puts one before `pane-body-<key>` for every other main pane, and the empty main pane has `#pane-call-slot-empty` — in the page's flow, so it pushes the page down; the slot has no height while empty (`ShellLayoutRml::CallSlotKey`). While the pane's top is covered (`CallRingCardCovered`: a page is pushed in the detail column (`CallPaneCoveredByPage`: its back shows; it covers the pane and its slot), an overlay layer or a dialog is open, the call picture fills the window — the Immersive layer — or the picture preview is up) the same card is mounted into `#shell-call-ring-mount` instead (`CallRingFloatRml`, z 53, centred at the window's top, no scrim); a ring's start closes the picture preview (z 56). The mounts move with the page / layer / dialog changes (`SyncLayout`, `RemountDialogChromeNow`, `MountOverlayBody`), never with the ring's state. The card takes no keyboard focus (`focus: none`), has no Enter / Esc binding and opens no modal. For `kCallRingTapGuard` (600 ms) after a ring's card first shows the keys are dimmed (`call_ring_locked`) and `ShellHost` ignores their clicks; a page switch or a mount move does not start it again. `CallRingState::thread_id` is the chat the ring belongs to: a call answered on the desktop closes the open layers and pops the pushed pages (`ShellHost::CloseAllLayers` and `PopTransient`, through `ShellCallChromePorts::close_all_layers`) and then calls `open_thread_` (`CallController::OpenChatOfAnswered`; no thread, nothing answered, a decline and the phone layout move nothing). The ring's card sits in the slot's upper mount (`#pane-call-ring-<key>`), above the call going on (`#pane-call-live-<key>`, step C below). Width: from 1100dp of window the path is the phone's 148dp, below it the short 44dp one (as the connecting card). In the slot the cards follow the **main pane's** width, not the window's (the pane can be 420dp, or 240dp with the side panel open): after each layout `ShellHost::ApplyCallCardFits` (from `NotifyFrameEnd`) measures the pane (`.shell-pane`, whose width never depends on the card) and picks each mount's form with `CallCardFitFor` from the widths `CallRingCardWidths` / `CallLiveSlotWidths` compute (the RCSS's numbers, by key count and card kind), narrower at once and wider only `kCallCardFitHysteresisDp` (8) past the edge, so a width on an edge cannot flap; the form is a set of cumulative classes on `#pane-call-ring-<key>` / `#pane-call-live-<key>` (`call-fit--no-avatars`, `call-fit--icons`, `call-fit--folded`), never a remount, re-applied when a mount is rebuilt. In order: the avatars go (the pair, the caller's, ours); then the keys' words (icon-only keys, 48dp, still 44dp targets; the picture's toggle words too); then the secondary keys (Show video, Speaker, Camera, Add people, More) fold into the overflow key `#…-overflow` — `ShellHost::CallMore` lists the folded keys first, then More's own — a video ring's voice answer becomes a small 44dp key, the margins tighten and the tall cards (a ring, a call connecting) put their words above their keys. Mute and End, Decline and the answer never go. The floating forms (the window's width, up to 800dp) take no fit.

**The split column's in-call card and the call's picture.** A split column has no call bar, no corner chip and no full-window layer by default any more. The call going on is mounted by `ShellHost::MountLiveSlot` into the current main pane's slot under the ring's card (`#pane-call-live-<key>`, `CallLiveSlotRml`), on every main pane: the call's own chat (under its header), another chat, Contacts, Settings, the AI page and the empty main pane. What goes there (`CallSlotContentFor`): the **in-call card** (`#call-live-card`, the ring card's frame, fixed height `kCallCardHeightDp`; before connect (`story_active`) the taller `call-live-card--connecting`, `kCallCardConnectingHeightDp`: our round avatar and theirs (a group: its picture alone), the name, the line (`call_in_progress_subtitle`) and three rows of the connection story, the current one marked (`CallCardSteps` picks the rows, the current step last once two are behind it; bound `call_in_progress_card_step1..3` / `_step_current`, so a step moving on is a dirty), the fixed height again at connect (the story ending remounts the chrome anyway); connected: round avatar, name, one status line `call_in_progress_card_status` and a plain sentence `call_in_progress_card_note`, both decided by `CallCardLine` and bound; the avatar dims with `call_in_progress_card_dim` on hold / reconnecting; labelled keys Show video (when it applies), Mute, Speaker (with an earpiece), Camera, More (add people / make a group / flip, a context menu; only when one is offered), Try again (a failed call), End — the one red key, always the right-most, Cancel while ringing, Leave in a group); a click on its blank area opens the call's chat (`call_card_open()` → `CallActionsPorts::open_call_chat`, a key's click is the key's alone); a group's offers and guest rows go under the card. Or, in the call's own chat (`ShellHost::InCallChat`: the main pane is `chat` and `SetOpenChatThread` names the call's `CallInProgressState::thread_id`) with video (`CallHasVideo`), the **call's picture** in place of the card (`#call-picture`: their camera, ours small in a corner, their round avatar while their camera is off; a group's equal-tile grid or its spotlight with a strip (below), ours as the small corner window; the name and status top left, the toggles Hide video / Fill chat column (Restore) / Fill window top right, the same keys on a see-through strip). **The keys fade when still** (`CallPictureKeys`, one listener set on the shell document): in two thirds, the filled column and the full window, after `kCallPictureKeysIdle` (3 s; the mockup says only "a few seconds") with no pointer movement over the picture and no key pressed, the picture gets `call-picture--idle` and the RCSS fades the keys and the toggles (hang-up, always the last key, stays: the red line) - a class, never a remount; the shell's frame loop wakes once for the deadline (`SecondsUntilDue`), nothing runs per frame while idle. A move over the picture or any key press brings them back; they do not fade while the pointer is over a key or a toggle, or while a ring, reconnecting, our video paused or a hint to act on is up (`ApplyCallChromeSnapshot` sets the attention). A press on a faded key, or on one a move showed less than `kCallPictureKeysWakeGuard` ago (a touch tap), is swallowed in the capture phase and only brings them back. A remount shows them again, also on a picture it left in place (the same markup): the state and the class have one writer (`CallPictureKeys::SetIdle`), so a key is never invisible while it acts. Its size is the RCSS's: the slot (`shell-pane-call-slot--picture`) takes `66.667%` of the chat column, header included, and gives way so the transcript keeps `kCallPictureReserveDp` (a single-line composer bar with its margin + two message rows; the composer floats over the transcript, so its growing never resizes the picture) — `CallPictureHeightDp` is the arithmetic (776 → 517, 600 → 372). `ShellState::call_picture` (`CallPicture`, back to TwoThirds for each new call): **Collapsed** (the card, with Show video; no frames copied), **TwoThirds**, **FillColumn** (`shell-pane--call-fill`: transcript, banners and composer hidden), **FillWindow** (the picture in `#shell-call-in-progress-mount` as `.shell-layer-call-immersive`, z 45, over the whole window, with its own keys and Restore. There is **no chat column and no Hide chat / Show chat toggle** (owner, 2026-12-09: whoever wants to chat presses Restore, which is the normal arrangement; the former 320dp strip, `ShellState::call_strip_*` and `ApplyCallStrip` are gone). The call's chat slot holds nothing then (`CallSlotContentFor` None: the picture is the call). Entering it opens no chat under the picture; Restore / Escape open the call's chat when another page was showing (`open_call_chat`). The chat under the picture counts as not on screen (`ShellChromeSnapshot::call_picture_covers_chat`, `ChatTranscriptOnScreen`): nothing arriving meanwhile is marked read. The Ask AI panel closes on entering it (`SetCallPicture`) and `OpenAskSide` refuses while it lasts: never a sliver over the picture. The wide call is the top interruption (`ShellInterruption::Top`) while it lasts.) The open chat changing with nothing else (a chat opened straight through the messaging layer) is seen at the next frame during a wide call (`NotifyFrameEnd` compares `SetOpenChatThread`'s answer with the last one) and remounts the call chrome (posted) when the slot's content or the call-chat flag no longer match. A video call with no chat on this device gets Show video on its card, straight to FillWindow. Where the card has Show video is written into its markup (`CallVideoKeyPlace`); whether the call has video is bound (`call_in_progress_has_video`, set from `CallHasVideo` on every apply and dirtied when it changes), so a camera coming on or going off shows or hides the key and the status line's camera icon with no remount (a guest's card in a group never changes content, so nothing else would redo it). `ShellHost::CallPictureOnScreen` (FillWindow, or the picture in the slot; the phone always) gates `CallController`'s frame copies and uploads (`ShellCallChromePorts::call_picture_on_screen`, `SubmitCallRosterTiles(..., on_screen)`). Escape, one thing at a time: a dialog / a layer → a group spotlight back to the grid → FillWindow / FillColumn back to two thirds → the usual back. The wide call is the top interruption (`ShellInterruption::Top`, `LiveSessionOn`) only while its picture fills the window with nothing open over it: a layer over the card is the top, and the card is under its scrim as the old bar was (z 45 < 50). A ring during FillWindow floats over it (`CallRingCardCovered`). A page pushed in the detail column (Blocked people, Groups, a contact opened from a chat: its back shows) covers the pane and its slot, so while one is up the slot holds nothing (`ShellHost::CallSlotContentNow`: no picture under the page, no frames for it) and the in-call card floats at the window's top in `#shell-call-in-progress-mount` (z 45, over the page; `CallInProgressRml`, `CallPaneCoveredByPage`) with its hang-up key, as it does for a pane with no slot; popped, it is back in the slot. That mount's wide markup is left in place when unchanged (a remount never rebuilds a key under a press). A full `SyncLayout` (a layer, the side panel, a page change) does rebuild every pane and so the slot's cards; a press on a call key held across one would lose its click (the engine drops a press whose element is destroyed), so `CallKeyPress` (a listener on the shell document) remembers which call key took the press (a `button` with a `call-` id and a click action), notices it destroyed or taken out of the document before the release, and clicks the rebuilt key with the same id once if the release lands on it within 8dp and 2 s (`Element::Click`: the key's own handler runs, so the ring's tap guard still holds); a release elsewhere is no click, and a key that was not rebuilt is left to the engine.

**The Chats list and the Chats icon during a call.** In a split column the row of the chat a ring or a call belongs to says so: `SessionDisplayRow::call_state` (`kSessionCallRinging` / `kSessionCallInCall`, 0 for every row on the phone) and `call_text` ("Incoming · voice call" / "Incoming · video call" / "In call 02:14", `sidebar.call.*`), set by `UpdateSessionCalls` (`gui/chat/SessionCallRows`) from the chat ids of the ring and of the call in progress (a call with no chat on this device, e.g. a guest in a group, marks no row; a ring wins over a call on the same chat). `sidebar.rml` shows a ringing row tinted with a green ring on its avatar, an in-call row with the words in green, both with a green dot on the avatar's corner (`.chat-row-livedot`) and the words in place of the last message. The chat layer does not read the shell's state: `ShellChromeSnapshot` carries `call_ring_thread` / `call_ring_video` / `call_thread` / `call_elapsed` (`ProjectShellChromeSnapshot`), and `ShellHost::SetOnCallRowsChanged` (fired by `RefreshCallIndicators` only when which rows are marked changes — the ring's and the call's chats, the ring turning video, the layout — not for the clock, levels or the ring's animation; on the phone layout only when the layout crosses) is bound to `ChatController::OnCallRowsChanged` in `Application`. Only the rows whose mark differs are rewritten (the old call's and the new one's); the list is dirtied at the same size, so its rows stay as elements and the scroll and selection are untouched. The clock's tick goes to its own callback (`ShellHost::SetOnCallClockChanged` → `ChatController::OnCallClockChanged` → `ApplySessionCallClock`; a split column, a call in a chat only): it rewrites only the scalar `call_row_text` (the in-call row binds it) and walks no row, never the list. `ApplySessionList` marks fresh rows with the same function.

**Group tiles (split).** In a group call's picture (`#call-picture` / `#call-window-picture`) the people are equal tiles in `#call-picture-grid-area` (`.call-picture-grid`, scrolls inside the picture), the columns by the number of **others** (we are never a tile; our picture is the small corner window `#call-local-tile`): `CallGridShapeFor` — 1 → 1 column, 2 → 2, 3–4 → 2, 5–6 → 3, 7–8 → 4, more → 4 with extra rows. `ShellHost::ApplyCallChromeSnapshot` writes `grid_cols` / `grid_rows_fit` (1 row centred, 2 rows, 3 rows share the height; more scroll) into the bound `call_in_progress_grid_cols` / `call_in_progress_grid_rows_fit`, which the area's classes `call-picture-grid--c1..c4` / `--r1..r3` read; each person is one `.call-grid-cell` (its padding is the gap) holding a `.call-tile` card, the picture and the name under it, or, with no picture (camera off, beyond the decoder's limit: `has_remote_video` false — the limit is the media layer's, not the UI's), the round avatar and the name. The order is the roster's (`call_participants` by identity), so speaking or joining never reorders it; whoever speaks has the lit edge (`shell-call-peer-card--speaking`); a click spotlights that person (`call_spotlight(stream)`), never automatic. The spotlight is one big tile on the left (`.call-picture-spotlight`, with the fill / fit corner button) and a scrolling column of 176×99dp tiles on its right (`.call-picture-strip`, without us); a click on the big tile, the Back to grid key or Escape goes back. **Frames are copied only for tiles in view:** `ShellHost::CallVisiblePeerStreams` lists the peer tiles whose box (cut by each box around it up to the picture) has area — not those scrolled out of the grid or the strip — and `CallController::SubmitRosterTiles` hands it to `SubmitCallRosterTiles(..., visible)`; a tile out of view keeps its last frame and its stream stays live, and is copied for again when it comes back (nothing at all while the picture is not on screen, `on_screen`).

**Minimized chip placement (#166 / #189; the phone layout only).** The chip sits in the top-right corner (`shell-call-minimized-chip--tr`) until dragged. Dropped, it rests on the nearer side at the height it was let go — kept as a share of the band from 12dp below the top to 72dp above the bottom (`CallChipDock::Release` / `Place`), so a resize keeps it in the band — anchored on its own side so a chip that grows grows away from the edge. Thrown at a side edge it becomes a small round handle hanging 12dp past that edge (`--handle`); a tap, or letting it go away from the edge, brings the full chip back. The place (`CallInProgressState::minimized_side` / `minimized_y_permille` / `minimized_tucked`) lasts for the call; a rebuilt chip keeps the top the gesture last put it at ([CALLS.md § CallController / shell](../architecture/CALLS.md#the-call-screen-callpresenter-and-callcontroller)).

`RemountCallChrome` **defers** `MountInner` to the next UI turn (same reason as deferred `SyncLayout`): doing it inside an Rml Leave/Accept click destroys the event target mid-dispatch and can segfault. `SyncLayout` still fills mounts synchronously after the shell remount. `RemountDialogChrome` / `RemountPinGateChrome` use the same deferral.

**Why not always-mounted `data-if` for the Accept layer?** Binding state can be true and the frame loop can Present while Rml `data-if` leaves the overlay at `display:none`. Dialogs already use presence-based mount (`SerializeDialog` empty vs HTML) into `#shell-dialog-mount`. Call chrome and PIN gate follow that pattern on dedicated mounts so chat panes stay intact. Inner `data-if` (conflict copy, video stage/PiP) remains fine for fields *inside* an already-mounted layer.

Dialog open/close remount is owned by `ShellFeedback` (`dialog_open` / `dialog_close` → `RemountDialogChrome`). Callers of `ShowConfirm*` / `ShowAlert` / `ShowPrompt` must not also call `RequestSyncLayout` solely to show the dialog. PIN gate show/dismiss uses `RemountPinGateChrome` via `ShellPinGatePorts::remount_pin_gate`.

**Startup brand cover ([SERVICE_CAPABILITIES.md](../architecture/SERVICE_CAPABILITIES.md): clears with unlock / local messaging_ready, not mesh_ready):** `#shell-startup-cover` in `window_shell.rml` is a full-bleed logo + “Preparing…” layer (`startup_cover_visible`). It is armed from first paint, follows silent `unlock_in_progress` after `SettleStartupCoverArm` (DeferredStartup), and hides when the PIN gate is active or cold-start prepare ends. It does not remount; titlebar stays above (z-index). Mid-session unlock does not re-show it.

Timers (e.g. foreground relay poll) must never remount “just in case.”

### FlowCoordinator

`FlowCoordinator` (`feature/ui/FlowCoordinator.*`) coordinates multi-step modal flows over overlay layers:

- `BeginModal(layer_id, on_step_back, on_cancel)` — register handlers when opening a modal flow
- `HandleDismiss()` — called from `ShellHost::HandleDismiss()` before popping overlays; step-back handler can return to a previous step instead of closing
- `NotifyLayerClosing(id)` — sync controller state when the user closes the layer via scrim/×

Reference implementation: Forward to in `PeoplePickerController` (`OpenForResult`: choose, then the result returns).

### Pushed pages

Prefer `PushTransient("contact_detail")` over inline `show_detail_` flags in list RML. The shell renders the transient chrome (in a split column the page has its own back, `transient_back()`; stacked, the stack bar's). Controllers should listen with `ShellHost::SetOnTransientPopped()` to clear selection state.

**The stack bar** (a stacked column; projects/nav-stacks NV001, NV003). The shown stack has one bar, drawn by the shell above its pages (`ShellLayoutRml::StackBar`: `#shell-stack-bar` in a clipping host, z 32: over the pushed pages (30), under the status bar's band (35), the context menu, the call chrome and the layers). Its round chevron (`#shell-stack-back`, `stack_back()` → `RequestDismiss(Animated)`: the top thing goes as the system back takes it, sliding out as a swipe's release does) shows while the stack has an entry over its first page and the chat's own sheet does not cover it (`stack_back_shown`, `ShellHost::SyncStackBar`, run on every layout request, on a settings section's push or pop and each frame). It is not in any page, so it stays put while pages slide; with the first entry over the first page it fades in with the push and out with the pop or the swipe back to it (`StackBarTracks`, followers of every stack slide: `StackSlide`, the swipe's `also`). The pages draw no bar of their own (nv5): no back, no title, no material. The bar's host and the bar take no touches, only its buttons do, so the rest of the bar is the page's under it. Its material (a `.bar-material` child, the phone bar colour, and a 16dp `.bar-fade` under it) is the same on every page of the stack: clear at rest, shown once content is under the bar (`shell-stack-bar--scrolled`), frosted only then and only on the frosted surface (`shell-stack-bar--frost`, `ShellInterruption::ResolveFrost`'s `StackBar`). `ShellNavBarScroll` reads the top page (`ShellHost::ShowStackTopBar` tells it which: a first page, a chat, or a page and the element holding it, the pushed layer or a settings page's view) and sets `--scrolled` and `shell-stack-bar--hidden`; it shows again when the top entry changes, except over a chat whose header stays hidden. See *Stacked column chrome* for the states. Its centred title (`stack_title`, `#shell-stack-title`; NV004) is the top entry's, and `stack_title_under` the title of the entry under it; a pop or a swipe back cross-fades the two as the pages slide (`StackBarTracks`), and a new top puts both back to the stylesheet's. The shell asks the owners for the titles (`ShellHost::SetEntryTitles`, set in `Application`) on each sync rather than being told, so a covered page of the same view keeps its own and a rename or a language change shows on the next frame: `ContactsController::PageTitle` (Contacts, Groups, New chat, Blocked, a person's name), `PeoplePickerController::PageTitle`, `DocumentPages::PageTitle` (a file's name: a licence, an attachment read in the app), `ChatController::GroupInfoTitle` and `SettingsController::SectionTitle` (a section's, a security page's). A chat's centre is its own (none in the bar). On a tab's first page the title is its large title's (`ShellHost::FirstPageTitle`: Chats', Settings'; Home has none, NV009), shown only once the large title has scrolled away: the bar's `--first` and `--collapsed` classes (`stack_first_page`, `large_title_collapsed`). It fades in on the way and goes at once on the way back, so a pop that lands on a first page with its large title showing cuts to no title instead of fading the name out over the large one; under the first entry the bar's title fades back in on a pop only if it was showing. The top page's items are the bar's too (nv4a): each page that has any has a `<key>_bar` view (`ViewCatalog::BarKey`; `home_bar` with the menu and Edit Home, `sidebar_bar` with scan and compose, `contacts_bar` with add, `settings_subpage_bar` with a pick-one page's "?", `document_bar` with an attachment's "Open in another app" (projects/in-app-reader IR002; in a split column `document.rml` has it in its own row)), whose root names the page's data model, so its handlers are the page's. `ShellHost::MountStackBarBlocks` mounts the top entry's (or the tab's first page's, `ShellLayout::StackBarView`) into `#shell-stack-block` and the one under it into `#shell-stack-block-under` whenever the top changes and after every rebuild of the root; a slot keeps what it holds while its view is the same (`mounted-bar`). The two cross-fade with the slide like the titles; only the top slot's buttons take touches, and none while the bar is hidden. A first page's left item (Home's menu) sits where the chevron does, the items 12dp from the right edge, 4dp apart. The AI drawer is above the bar (z 33), so its scrim covers Home's menu. The pages draw no small title of their own: the views have none, the people picker's row is hidden in the page sheet (`.people-picker-title`; the rail's card keeps it), and the pushed pages' large titles (Groups, the blocked list) are a split column's.

**Places are pushed, tasks are sheets** (iOS). A place you go into and come back from is a pushed page on the transient stack: a contact or member page, group info, a group's member list and its Add members. A task you finish or cancel is a page sheet (`PushLayer`): share / QR, add a contact, choosing people (forward, call guests), the group link, leaving a group, reactions, the news reader, Ask AI, emoji, editing Home. So a tap on a page over a page pushes one more page with a back button, never a stack of sheets. **A new group is two pushed pages**, the same flow in every layout (Hongwei 2026-12-24; projects/nav-stacks § 4): the pick (`people_picker`, Cancel and Next at its foot) and, on Next, its name (`people_picker_name`, `PeoplePickerController::kNamePageKey`: the help, the name field, who is in it, Create group), each pushed over where the user is (New chat, the Groups list, a direct chat, a call, whose screen goes to its chip so the pages are seen; `PeoplePickerNamesGroup`: a free pick, from a direct chat, a group from a call). The name page's back, or the system back, goes back to the pick with the ticks kept; Create closes both pages and opens the new chat.

- `PushTransient(spec)` returns the page's id; the owner keeps it. `HasTransient(id)` (any tab's stack), `TransientOnShownStack(id)`, `CloseTransient(id)` (pops it and every page over it on whichever stack holds it, top first, each heard by `on_transient_popped_`) and `PopAllTransients()` (the shown stack: an answered call, opening a chat) are the rest of the stack's surface, as ports in `ShellNavigationPorts`. Group info judges "the chat was left" only while its page is on the shown stack (`GroupInfoPageShown`): on a tab left it waits with its chat.
- Stacked, the page under the top one is drawn too (`ShellLayout::TransientUnder`, `#shell-transient-under`, `.shell-layer-transient--under`: 30% left, inert, with its `.shell-under-dim`), so the swipe back shows it moving home. A chat under the first pushed page is marked the same way (`ChatUnderTransient`, `.shell-chat-overlay--under`).
- **One view, one model.** A view is mounted once; a page under one with the same key (a person over a person, the member list under Add members) is drawn blank (`TransientUnderBlank`). The page's id is its route's key: its owner keeps what each of its pages shows under that id, forgets it when the shell reports the page popped (`SetOnTransientPopped(key, id)`), and refills the one model when the shell names a page the top-most of its view again (`SetOnPageShown(key, id)`, after pops; never for a page just pushed): `ContactsController` keeps each covered contact page's person and group admin card (`CoveredDetail`), `PeoplePickerController` each page's list and group. The chat's entry keeps its thread (`open_chat`); `SetOnCompactChatShownAgain(thread_id)` opens it again in the one chat model.
- Pushed pages have no title row; the contact page, group info and the member list use the stack bar's title (the picker's own row is hidden there, keeping its place).

### Dismiss pipeline

Escape, chrome back buttons, and swipe gestures share `ShellHost::RequestDismiss(style, force?)`:

| Input | Typical target |
|-------|----------------|
| Escape / system back | (stacked) the AI drawer, else `ShellInterruption::Top`'s layers, else the shown tab's top stack entry (a page or a settings section), else the chat's sheet or the chat; on a tab's first page (AI, Chats, Settings) nothing: the platform's |
| Stack bar chevron (`stack_back`, stacked) | As the system back, animated: the top thing slides out |
| `transient_back` (a split column's pushed page) | Forced transient |
| AI drawer ✕ / scrim (`close_ai_drawer`) | Forced `DismissTarget::AiDrawer` (slides out, then closes) |
| Horizontal swipe | Same as back for the stack's top entry (`ShellSwipeBackGesture`): from anywhere on transient pages and settings detail; edge-only (28dp) in the chat overlay; none on a tab's first page |

The horizontal swipe-back gesture is decided by [`ShellGestureAxisLock`](../../src/view/ShellGestureAxis.h), which commits the dominant axis after the deadzone.

## RML / data model

Root document: `assets/samples/window_shell.rml` with `data-model="window"`.

| Callback | Action |
|----------|--------|
| `select_nav_tab(tab)` | Switch nav tab (`home`, `sessions`, `contacts`, or `me`; see *Tab switch*). The capsule shows `home`, `sessions` and `me`; `contacts` does nothing there (Contacts is a pushed page). A second `home` on a stacked AI page opens the AI drawer. |
| `open_settings_from_avatar()` | Open Settings (the Me tab) |
| `open_ai_drawer()` / `close_ai_drawer()` | Home stacked: open / close the AI conversation drawer (`ai_drawer_open`; see *AI drawer*) |
| `open_scan_qr()` | Open the transient scanner (the Chats bar, the contacts list) |
| `stack_back()` | The stack bar's chevron (stacked): back, animated (see *The stack bar*) |
| `toggle_auxiliary()` | Open/close preview sheet/panel |
| `open_auxiliary()` | Open preview when available |
| `transient_back()` | Pop transient stack (a split column's pushed page; stacked uses `stack_back()`) |
| `close_layer(id)` | Close overlay layer |
| `dismiss_banner()` | Hide banner |
| `dialog_ok()` / `dialog_cancel()` | Dialog buttons |
| `titlebar_minimize()` / `titlebar_toggle_maximize()` / `titlebar_close()` | Desktop custom title bar window controls (macOS traffic lights or Win/Linux icon strip). On Windows / Linux the close button follows `MachinePreferences::close_action` (`ShellHost::TitlebarClose`, `CloseRequestPolicy.h`): `ask` (default) shows a dialog with "Keep running" / "Quit" / Cancel and a "Remember my choice" box (Cancel does nothing; ticked stores the choice), `background` hides the window into the tray icon (minimizes to the taskbar during a call, or when no tray could be created), `quit` quits; Alt+F4 always quits; Settings → Help → "When closing the window" changes the choice. The tray icon (`TrayIcon`, SDL tray API; a static icon with "Show window" and "Quit", the menu opens on click) is optional: on Linux it needs GTK 3 and libayatana-appindicator3 / libappindicator3 at runtime, and without them or a tray host the app behaves as if there were no tray, silently. Ctrl+Q and Settings → Help → Quit PP quit through `DesktopWindowChrome::Quit` |

The status bar binds `statusbar_visible`, cluster fields (`statusbar_brief_*`, `statusbar_direct_*`, `statusbar_help_visible`, `statusbar_inbound_*`, `statusbar_label*`), and `statusbar_activity` (no click callbacks — display-only). Product work: [network-status-chrome](../../projects/network-status-chrome/).

Nav rail badges bind to `window.nav_badges` (`sessions_unread`, `contacts_unread`, and a split column's `sessions_call`: a green dot on the Chats icon, `.shell-nav-call-dot`, while a ring or a call is up and another tab than Chats shows — set only by `ShellHost::RefreshCallIndicators`; `set_nav_badges` keeps it when `BadgeAggregator` sends its copy). `sessions_unread` is aggregate chat unread; `contacts_unread` is reserved for future contacts-tab queues (not chat unread — currently always 0). There is no attention dot on the Me tab or on Settings rows: the network reachability state shows only as text (status bar, Network page), never as a dot (owner decision 2026-11-27). Refreshed by `BadgeAggregator` on messaging events.

Pane bodies live in `assets/views/*.rml` and mount into `#pane-body-{key}`. The nav rail mounts from `assets/views/nav_rail.rml`.

## Home landing

Home is Home's page (`home.rml`), not the chat panel: stacked it is the tab's first page, split it shows in the detail column under no chat:

| Region | Content |
|--------|---------|
| Top left | Brand wordmark (`app.name`) + tagline |
| Optical center | Composer mounted into `#home-composer-mount` |
| Below composer | Soft suggestion chips (`send_suggestion`: find someone, headlines, articles, get started, capabilities) |

Sending from Home mints an AI thread, switches to Sessions, and opens chat (`EnsureHomeOutboundSession`). Stacked, Home mounts `#pane-body-home` inline in the nav page (no separate bottom composer slot).

## Composer chrome

Primary panes may set `provides_composer = true` on `PaneSpec`. The shell mounts `assets/views/composer.rml` into a dedicated slot instead of embedding the prompt inside pane scroll content. **Exception:** Home mounts the same composer body into `#home-composer-mount` inside the landing view so the prompt can sit centered with chips.

| Layout | Mount target | Structure |
|--------|--------------|-----------|
| Split (chat) | `#pane-composer-{key}` | Below `#pane-body-{key}` in the primary column |
| Split (home) | `#home-composer-mount` | Inside home landing stage |
| Stacked | `#shell-composer-mount` | Sessions overlay only |
| Stacked (home) | `#home-composer-mount` | Inside home landing; no bottom dock |

Stacked, the composer appears on the Home landing (centered) or inside the Sessions chat overlay after selecting a thread (or after starting a chat from Home). Sessions and Contacts list pages do not show the composer.

## C++ usage

```cpp
// Application owns the one ShellHost (`shell_`); presenters reach it only through shell ports.
shell.RegisterPane({
    .key = "home",
    .rml_path = "views/home.rml",
    .role = PaneRole::Primary,
});
shell.RegisterPane({
    .key = "chat",
    .rml_path = "views/chat.rml",
    .role = PaneRole::Primary,
    .provides_composer = true,
});
shell.SelectNavTab(NavTab::Home);
shell.OpenChat(thread_id, NavTab::Sessions); // a route: the shell shows it as the column allows
shell.SyncLayout();

ShellFeedback::ShowBanner(shell.State(), "Offline");
ShellFeedback::ShowConfirm(shell.State(), "Title", "Message", [](bool ok) { ... });
```

Call `ShellHost::Update(context)` each frame (resize, toast expiry).

## Desktop custom title bar

On desktop (`Platform::IsDesktop()`), the SDL window is created **borderless** and `#shell-titlebar` draws the caption (product name via `i18n:app.name`) plus window controls. Drag and edge-resize use `SDL_SetWindowHitTest` (`DesktopWindowChrome`). Mobile builds keep the native/system chrome and omit the title bar.

Control placement is platform-adaptive:

| Platform | Controls | Placement |
|----------|----------|-----------|
| **macOS** | Drawn traffic lights (close → minimize → zoom) | Leading (left); hit-test excludes left band |
| **Windows / Linux** | Icon strip (minimize / maximize-restore / close) | Trailing (right); hit-test excludes right band |

On macOS only, `DesktopWindowChrome::RefreshAppearance()` shapes the borderless `NSWindow` (`WindowChrome_Darwin.mm`): the content view's layer clips the window to an 18pt continuous corner (`kWindowCornerRadiusPt`, a single constant) and the **same layer** draws the hairline outline (`borderWidth` = one device pixel, 0.5pt on Retina; `borderColor` = the shell's `.shell-body--framed` colour, light or dark, set through `DesktopWindowChrome::SetFrameDark` from `Theme`), so the window edge is one system-drawn curve. Corners and outline go away while maximized/fullscreen. The window shadow is re-invalidated after the first presented frame and, debounced (200 ms of quiet), after a resize, a screen or scale change (SDL window events in `DesktopWindowChrome`); the outline width follows the screen scale in the same step. The window is created with `SDL_WINDOW_TRANSPARENT` and the GL backbuffer clears to alpha 0 so clipped corners composite to the desktop (not opaque black). The shell therefore draws **no** border or radius of its own on the Mac (`.shell-body--framed.shell-body--round { border-width: 0dp }`); do not add `border-radius` to `.shell-body` for it — a second, app-drawn curve at the same radius shows as a jagged double edge. On Windows 11 the same call asks the DWM to round the window itself (`desktop::RequestSystemRoundedCorners`, `WindowCorners_Win32.cpp`: `DWMWA_WINDOW_CORNER_PREFERENCE` = `DWMWCP_ROUND`, dwmapi loaded at run time; Windows 10 refuses and stays square; the DWM squares a maximized window). Only when the system took it (`window_corners_small`) does the 1dp outline get the system's small radius (`.shell-body--framed.shell-body--round-small`, 8dp); the macOS outline is the system layer's (above), 18pt.

Zoom / maximize both call `DesktopWindowChrome::ToggleMaximize()`. RML binds `titlebar_traffic_lights` (true on macOS desktop) to choose the cluster.

A double press on the draggable title-bar area also calls it (`DecideTitlebarDoubleClick`, `TitlebarDoubleClickPolicy.h`). The drag area is an SDL hit-test region, so the window system takes the press: Windows handles a caption double-click natively; X11 never delivers the press, so `DesktopWindowChrome` counts the consumed presses from `SDL_EVENT_WINDOW_HIT_TEST` (`DragPressTracker`); macOS keeps the existing mouse-button path (`clicks == 2`). Wayland posts neither, so a double-click there is not detected.

`content_top_dp` includes `titlebar_height_dp` (36dp) on desktop so `#shell-root` and banners sit below the bar. The title bar is a **platform** feature (present at every width, the capsule's too), not the rail's.

## Status bar

With the rail and a pointer (`ShellStatusbar::RefreshVisibility`, AL008, Hongwei 2026-12-18: the rail gives it room, at any column; a 24dp bar is too small for a finger, so touch has none; the pointer is `desktop_computer` until the input is detected), `#shell-statusbar` is a thin (24dp) read-only bar at the bottom of the document (sibling of `#shell-root`). Spec: [network-status-chrome](../../projects/network-status-chrome/).

| Side | Content |
|------|---------|
| Left cluster | **Brief** · **Direct** · divider · **Help** · **Inbound** · **Load** pills (`circuit N` / `media N` when helping and count > 0) · sparse label. Click opens hybrid network-status popover. |
| Right | `statusbar_activity` — ephemeral busy text (Thinking…, tool labels, Preparing…) via `ShellHost::SetActivity` |

Data comes from `MessagingShellPorts::statusbar_cluster` (facts, polled in `ShellHost::RefreshStatusbarCluster`), worded by `BuildStatusbarClusterSnapshot` (`gui/shell/StatusbarText`). What it shows follows the facts: every device shows Brief+Direct; a node (Help the network on) adds Help+Inbound; Load only when count > 0. More status can join the bar later. Circuit/media aggregates from `RelayRuntimeStats` (`CircuitRelayService` / `MediaRelayService`).

**Click → hybrid popover (s2):** Left cluster is a hit target (`toggle_statusbar_popover`). Opens `#shell-statusbar-popover` above the bar (inspect Brief/Direct/reachability summary, help echo, UPnP when helping, mesh traffic — links, relays parked on (or none, when behind NAT), up / down rate, round trip, resend % — helper load aggregates plus the rate relayed for others, last libp2p error) with **Test again** and **Open Network settings…**. No capability toggles. Escape / scrim dismiss.

`#shell-root` is inset with `bottom = statusbar_height_dp` while visible. The bar owns the screen's bottom edge: it runs under the home indicator (its height grows by the inset, its content above it) and the column above takes no inset of its own; a keyboard or the emoji keyboard covers it, and the column lifts above that alone (`ShellHost::ApplySafeAreaLayout`). The capsule and touch omit the bar (Settings → Network has the same facts).

The top `.shell-activity-strip` (3dp progress pulse) remains where the bar is not (the capsule, touch) when `activity_visible`; it is hidden while the status bar is showing (`activity_visible && !statusbar_visible`) so busy state is not duplicated.

## Stacked column chrome

With the capsule, and in a stacked column beside the rail (the tab bar is the capsule's):

- **Tab bar** is a 66dp band plus the bottom safe area holding the floating capsule of three segments (see *Phone tabs* above).
- **Bottom surfaces** paint down through the home-indicator strip. `ShellLayout::ComputeCompactChromeLayout` takes a `CompactBottomSurface` (`None` / `TabBar` / `Composer` / `Page`). Without a keyboard the document is full-bleed and the surface pads itself by the inset. With a keyboard-sized inset (>= `kImeLatchMinDp`) the previous behaviour applies.
- **Pushed pages** (the chat over Chats, a pushed page, a settings page and its sub-page) slide in from the right and slide out on back, by the button or a swipe from wherever the finger lets go; a swipe let go short slides back. Every push squeezes what it covers, iOS style: it stays under the page, drifts 30% of the width to the left and dims (its `.shell-under-dim`) as the page covers it, follows a swipe back's finger, and comes home with the page (`ShellHost::UnderPageFor`). What is under: for a chat opened from Chats, the list (`shell-nav-page--under`); for the first pushed page, the chat it was pushed over (`ShellLayout::ChatUnderTransient`) or else the tab's own page (`NavPageUnderTransient`, also `shell-nav-page--under`); for a page over a page, the page under (`TransientUnder`); for a settings page, the Me page (`settings.rml` keeps it, `#settings-home-view`, `--under` while a section shows); for a page pushed over a section, the section (`#settings-detail-view`, `--under`). The tab bar stays where it is over pages pushed on Home and Chats; a chat and anything pushed on Settings hide it. A chat opened from Home has nothing under it: Home is the AI chat's empty state and shares its one composer, so it cannot be drawn under that chat. How: *Motion* below.
- **Motion** — what moves alike runs alike, from one place. `view/shell/Motion.h` holds each kind's time (push 0.3s, sheet 0.3s, AI drawer 0.25s, a dropped floater's snap 0.25s; one ease-out curve), and the shell waits exactly that long before it takes a page away (`MotionSpec::CommitDelayMs`, ShellHost's dismiss). `view/shell/Slide` is the one slide: a surface between shown (progress 0) and hidden (1) with what moves with it, as three recipes. `Slide::Push`: the page from the right, the page under 30% left and its dim. `Slide::Drawer`: the AI drawer from the left (a window's width, its edge shadow too) and its scrim. `Slide::Sheet`: a page sheet, the call page's sheet or a phone menu (`ContextMenuHost`) from the bottom (a window's height) and its scrim, as dim as its stop. Buttons, keys and scrims play it (`Play`), a finger holds it (`Hold`: `ShellSwipeBackGesture`, `ShellPageSheetGesture`, the menu sheet's drag) and lets go by playing on from there. Shown is where the stylesheet rests everything: a slide that comes to rest there gives each value back to it (no inline transform or opacity left), so the stylesheet and the code cannot drift apart unseen. The slides are explicit animations in dp (`Element::Animate`, the start given). No CSS transition or keyframe moves these surfaces: the engine starts a transition only on a class change, never for an inline style, and turns a percent transform into pixels from a width a page just built does not have yet, so the old `shell-page-enter`, drawer and sheet animations never moved and a sheet's close jumped. A phone menu closes at once; only its sheet stays a moment, inert and without the menu's ids, to slide out. CSS keeps the motions that run on laid-out elements by a class change: a sheet's stop (its `top`, as long as `Motion::kSheet`), a sheet's steps (the people picker's, built with the sheet and moved by percent when the step changes, as long), the tab bar's pill, a round button's press.
- **Root pages** (Chats, Me) have a large title that collapses on scroll into the stack bar's title; the bar's material shows once it has (`ShellHost::SetLargeTitleCollapsed` → `ShellNavBarScroll::SetFirstPageScrolled`). Home has no title (NV009); its bar's material follows the same scroll. A first page's bar never hides. Shell field `large_title_collapsed` is set by `ShellLargeTitleScroll`: one Scroll listener on `#shell-nav-page` that reacts to `.root-scroll` targets and reports only when the 52dp threshold is crossed (a view's shown scroller: data-if only hides, and Home keeps its widgets' one hidden). A root page's scroller is `.root-scroll` (Home's minimal page `#home-landing` — its 动态 widgets page when that is on — Chats, Me); it scrolls as every page does (*How a page scrolls* below). On Home a drag to the right still opens the AI drawer (ShellDrawerOpenGesture): each takes its own direction.
- **Chat header** (stacked) is 56dp (40dp avatar, name, subtitle) and is the stack bar's (`chat_bar.rml`, nv4b): right of the chevron from 64dp to the screen's edge, call / Join and more 8dp in, the search and forward rows in its place while those modes are on; an AI conversation's has its new-conversation button at the right instead. The overlay has no bar of its own; the stack bar's material is always on over a chat (the transcript runs under it), and the chat's content starts 63dp down (the bar and 7dp). It hides on scroll: `ShellNavBarScroll` (one Scroll listener on the shell document) feeds the transcript's distance from its newest end to `NavBarCollapseModel::Bar` (hide 24dp away from where the user turned, show 32dp back or within 8dp of the newest end) and sets `shell-stack-bar--hidden` on the stack bar and `.chat-bar-hidden` on `#shell-chat-overlay` only when the state flips. Hiding is a transform (the stack bar and its material slide up out of view; a call bar or banner moves into its place); the transcript runs under the bar and its inset never changes, so nothing is laid out again. Never while the chat's search is open. The chat's working-set sheet and its scrim are above the stack bar (z 33/34), dimming it like the page; a page pushed on the phone closes the sheet first.
- **Pushed pages** (every page pushed on a stack, a settings page and a page pushed over it): the page's scroller is marked `nav-bar-scroll`. The same model on its distance from the top hides the stack bar (it slides up out of view) and, once content is more than 8dp under it, shows its material and fade. The people picker marks its list when it is a page (member list, add members, the new group's pick; the name page marks its body), not as a sheet; a page with no marked scroller keeps a clear bar that never hides. Stacked, their title is the stack bar's; in a split column the blocked list and Groups open with a 28dp large title in the content (`.page-large-title`), which scrolls with it. Page sheets keep their centred title row; a sheet with steps has its own bar there.
- **How a page scrolls** is written once (Hongwei 2026-12-24: as the person's page and a chat do), for every page in both layouts: a root page, a pushed page, a settings page, the chat's transcript, the Chats and AI lists, the new group's pages. Each view marks its one scroller `page-scroll` (beside the hooks the code reads, `root-scroll` and `nav-bar-scroll`); no page sets its own `overflow`. By touch (`#shell-columns.input--touch`, phone or tablet) it is `overflow-y: scroll` with `overscroll-behavior: contain`: it follows a vertical drag and springs back even when everything on it fits, and it draws no scrollbar and keeps no width for one. With a pointer it scrolls when it overflows (a wheel cannot move a page that fits) and, in the rail, has the thin desktop bar (rail.rcss, its colour in colors.rcss.tmpl), a narrow window's stacked column too. A page's scroller spans the page's width, so a drag at its edge moves it too (a page's side margins are inside it). Pulled past its edge, it cuts what it holds at its box even when it all fits (pp-cpp-ui 0.13.3), so a short chat on a tablet does not draw over the status bars. Sheets keep their own scrollers, and the recovery words page fits the screen by design. `RootPageScrollTest` drags every page, on a phone and in a split, and holds it to the person's page's pull and rest; `OnlyThePageScrollRuleScrollsByTouch` keeps the rule the only one.
- **Safe area** — top is edge-to-edge (body background under the status bar); `#shell-root` / chrome use `content_top_dp`. Bottom still insets the shell document. Values come from SDL safe-area insets and `machine.json` `safe_area` prefs (`ShellHost::RefreshSafeAreaInsets`).
- **Materials** — default opaque `.surface-chrome`; one bar may add `.surface-chrome--frost` (see [UI_DESIGN_SYSTEM.md](UI_DESIGN_SYSTEM.md#compact-floating-chrome-materials)). Reduce transparency (Me → Appearance) applies `.surface-chrome--solid` and disables frost.
- **Interruption order** unchanged — only presentation differs; chat overlay hides bottom nav while open.

The rail's look (rail.rcss, AL008) keeps flat productivity chrome (no frost tier).

## Batches

- **Batch A:** Layout, navigation, Chat migration, DOM slots for feedback
- **Batch B:** Full interruption, feedback channels, confirm/banner in Chat
- **Batch C:** Activity strip → status bar; focus restore; docs
