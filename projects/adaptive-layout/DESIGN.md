# Adaptive layout — design

Decisions: [DECISIONS.md](DECISIONS.md) (AL001–AL008). This file says how they fit together and what they replace.

## Terms

The names we use for these pieces in talk, docs and, after the build, in code (Hongwei, 2026-12-18).

**The window**

| Name | Meaning | In code (since al2) |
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
| Plus card | The card from the composer's "+" ([INPUT.md](../../docs/ui/INPUT.md)) |
| Emoji keyboard | The in-app emoji panel standing in for the phone's emoji keyboard |
| Keyboard | The on-screen keyboard or the emoji keyboard, one at a time; it follows its page ([INPUT.md](../../docs/ui/INPUT.md) § The keyboard, once merged) |
| Frost | The blurred glass under bars and the plus card |
| Large title | A root page's big title, folding into its bar on scroll |
| Rubber band | A root page stretching back when pulled past its end, even when its content fits |
| Press | A round button's pressed look ([INPUT.md](../../docs/ui/INPUT.md)) |

## 1. Today (2026-12-18, main at #1107)

- **One switch for the window.** `ShellLayout::ForDevice` decides it at 768dp (900dp on a tablet), from the window's
  width. `ShellState::layout_mode` holds the result, and everything follows it.
- **Two builders.** `ShellLayoutRml::ExpandedBase` builds the rail, the list pane, a splitter, the main pane and the
  side pane. `CompactBase` builds the nav page, the chat overlay and the capsule. `nav_rail.rml` writes every tab
  twice, once per branch.
- **Two navigation models.**
  - Phones have one `NavStack` per tab (Chat / Page / Section entries) under one stack bar (#1098).
  - The wide layout has panes. A feature sets the main pane (`set_primary_pane`). A pushed page is a one-level layer
    over the whole window with its own back, and a tab switch clears the tab (`ClearTabContext`).
  - A mode change converts one model into the other: `ShellHost::OnLayoutModeChanged`, and the `SyncLayoutMode` /
    `OnLayoutModeChanged` of Contacts and Settings.
- **Views picked by mode.** `ViewCatalog::KeyForLayout` mounts `<key>_wide.rml` when there is one; there are eleven.
  - Settings is three containers: `settings.rml` runs its own stack on phones, while the wide layout uses
    `settings_wide` + `settings_detail`.
  - The AI list is written three times: `ai_drawer`, `ai_list_wide`, and home.rml's desktop list.
- **Features branch on the mode.** 169 checks of `LayoutMode::` outside the tests: 84 in ShellHost, and 17 / 12 / 8
  in the Chat, Contacts and Settings controllers.
- **Only two places measure their real width:** the ask-AI side panel and the call cards.

## 2. Widths

| Window | Top level | Tab's column |
|---|---|---|
| under 600dp | capsule at the bottom | stacked: one page at a time |
| 600–763dp | rail on the left (64dp) | stacked: one page at a time |
| 764dp and more | rail on the left | split: the list 280–480dp, the page on top beside it |

- **The window decides only capsule or rail** (AL001).
- **The column decides split or stacked from its own width** (AL003): split from 700dp. The column is the content
  area beside the rail. The ask-AI side panel does not narrow it: beside a conversation too narrow for the panel, the
  panel is a drawer over the conversation (`ShellLayout::AskSideIsDrawer`). Opening the panel therefore never turns the
  column stacked, which would close the panel again.
- **Hysteresis:** both edges switch at once on the way down, and only 8dp past the edge on the way up.

Where devices fall:
- **Every phone:** portrait only, 320–440dp, so capsule.
- **iPad mini in portrait:** 744dp, so rail and stacked.
- **Other iPads in portrait:** 820dp and up, so rail and split. They had the phone layout until now (the 900dp rule).
- **iPad Split View:** a half or a third is the capsule; two thirds is the rail and stacked.
- **A desktop window:** narrowed, it drops the list at 763dp, then turns into the phone layout under 600dp.

## 3. One stack, two presentations

Every tab is a `NavStack`: its first page (the list), then what was opened from it. The stack, its entries and its
routes are the phones' (NV002, NV005). What the column does with it:

- **Stacked:** as phones do today. The top page fills the column; the stack bar over it shows the top page's title and
  buttons; the back chevron pops; a swipe from the edge pops.
- **Split:**
  - The first page stays on the left, with its own bar: the list's title and buttons, never a back.
  - The page on top is on the right, under the stack's bar. The bar shows a back chevron once more than one page is
    above the list.
  - With nothing above the list, the right side shows the empty state, as the wide main pane does today.
  - Picking a row in the list replaces everything above the list with that row's page. A page opened from the detail
    pushes onto it.
- **Crossing the edge** keeps the stack.
  - Split to stacked: the top page fills the column, and back walks down to the list.
  - Stacked to split: the list goes left and the top page right.
- **Pushed pages** (AL004) are entries like any other. In split they open in the detail column, never over the rail
  and the list.
- **Layers stay layers:** the sheets, dialogs, picture viewer, call layers and the ask-AI side panel are not pages.
- **Tab switches keep the stacks** in every layout (NV002 everywhere, AL002). A window crossing any width keeps every
  tab's stack.

What each tab's stack holds:

| Tab | First page (list) | Opened from it |
|---|---|---|
| Home | the AI conversations | an AI chat. Under no chat, split shows the Home page (logo, field, chips) in the detail column. Stacked, the Home page is the first page and the AI conversations are its drawer, as on phones |
| Chats | the chats | a chat, then what a chat opens (group info, a contact, a picture's page) |
| Contacts (rail only) | the contacts | a contact |
| Me | the settings home | a section, then its subpages |

Home is the one tab whose first page differs by presentation (list in split, Home page in stacked). It is kept as it is
today on both sides; see § 7.

## 4. Views

- **One file per piece** (AL005). The eleven `_wide` copies merge into their views. A view tells its widths apart by a
  class the shell puts on the column it is mounted in, never by the layout's name:
  - `column--narrow` when it is stacked;
  - `column--wide` for the detail column in split;
  - `column--list` for the list column.

  A size or a look that differs is a rule under the class. A part whose place differs (the order of a row, which bar
  holds a button) is written twice, and `only-narrow` / `only-wide` show one copy (components.rcss). They key on the
  root's class, so in the list column of a split the wide copy shows; the rule names the root by its id
  (`#shell-columns`), so no class-only rule that shows the part outweighs it. A part written twice never carries an
  id.
- **The look is the display's and the input's** (AL008), never the device's. The root class is the display's
  (`shell-body--capsule` / `shell-body--rail`, from the top level); `input--touch` / `input--pointer` is the input's.
- **Settings becomes one container:** the settings home as the first page and sections as entries. Its own phone stack
  and the wide pair (`settings_wide`, `settings_detail`) go. The section views' phone-only / desktop-only classes become
  width classes, or platform classes where the difference is the platform (hover, right click).
- **The AI list becomes one view,** mounted as Home's list column in split and as the drawer when stacked.
- **The stack bar is one bar in every layout:** `<key>_bar` views, the chevron, the title. In split there are two
  bars, the list's and the detail's.
- **Pointer and touch are not widths.** Hover bars, a right-click menu on a contact row and keyboard shortcuts follow
  the input (`ViewOnDesktop` today), not the column. They stay a separate axis.

## 5. Features and the shell (AL006)

A feature names a route (`OpenChat`, `OpenContact`, `OpenSettingsSection`, `PushTransient(key)`); the shell puts it on
the right stack and shows it as its column allows. The layout checks in present code go:

- `ContactsController`: `OpenContactDetailPane`, `SyncLayoutMode` / `OnLayoutModeChanged`, and the wide-only row menu
  (see Row menus below).
- `SettingsController`: `OnSelectSection`'s two paths, `SyncLayoutMode` and `compact_layout_`.
- `ChatController`: `SetPrimaryPane("chat")` plus `ShellOpenCompactChat`, which become one open.
- `PeoplePickerController`: `CompactLayout()`, and the wide picker chosen by `ViewOnDesktop` (see The people picker
  below).

That is the seam between view and present. It changes in one pull request agreed with the present layer's owner.

**Row menus.** Present has no state for the kind of input, and gets none.
- A controller offers a row's actions without checking any mode: it fills the row's menu actions whenever it has
  any.
- The view decides when to show them: on a pointer's secondary press (a right click), at the pointer.
- Touch shows nothing new; a long press on a touch row is a later, separate choice.
- The contacts row menu is the first such menu. The same rule holds for any later row menu.

**The people picker** is one controller and one view (`people_picker_wide` merges into `people_picker`). It has two
presentations, chosen by what the flow is, not by the layout:
- **A place of the group's** (a group's members, Add members): a page.
  - `PushTransient("people_picker")` in every layout, onto the stack of the tab it was opened from.
  - Stacked, it fills the column, as on phones today. Split, it opens in the detail column (AL004).
  - Today's page sheet for it on the wide layout goes.
- **A choice that returns a result** (Forward to, new chat, call members): a layer, as today. It is not a page
  (§ 3).
  - The controller asks for a sheet layer with one spec (`page_sheet`, `own_bar` when it has steps). It no longer
    sets `rml_path` or `modal`.
  - The shell presents the sheet by the top level, because a layer covers the window, not a column. With the capsule
    it is the phone's page sheet from the bottom. With the rail it is the centred card, as iOS shows a form sheet on an
    iPad.
  - The view's width classes fit the card's content.
- **A member's tap** has one decision in every layout: today's phone path, `ShowMemberTap`. The shell shows it as the
  action sheet with the capsule and as a menu at the tap with the rail, the same rule as the sheet.
  - The desktop-only shortcut goes. That shortcut is a member tapping a contact and going straight to the chat.
  - Hongwei chose the phone way for every layout (2026-12-18).

Its tests target these: the group page as a pushed entry, the choose flows as one sheet spec, and the member tap as
one decision.

## 6. What the person sees change

- A desktop window between 600 and 763dp keeps the rail and shows one page at a time; it had the phone layout.
- iPads in portrait (820dp and up) get the rail and the list beside the page; the iPad mini gets the rail.
- In the rail layout:
  - A pushed page (Blocked people, Groups, a contact opened from a chat) opens beside the list, with back. It no longer
    covers the window.
  - Switching tabs keeps each tab's place.
  - A window crossing a width keeps the place it was in.
  - Tapping a group member who is a contact shows the member's options, as on phones. It no longer jumps straight to
    the chat.
- Phones: nothing changes.

## 7. Left open

- **Home's first page.** Should it be the same in both presentations? Today's arrangement is kept: list in split, Home
  page in stacked.
- **One tab set** for the capsule and the rail (AL007 keeps them apart for now).
- **The call slot and the call card's fit** move with the detail column. The card already fits to its pane's width,
  so it is expected to need no change.
