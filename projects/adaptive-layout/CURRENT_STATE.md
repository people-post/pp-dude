# Adaptive layout — current state

2026-12-18:
- The design is accepted (AL001–AL008, Hongwei).
- The view/present seam (AL006, DESIGN § 5) and al1's commit order are agreed with the present layer's owner.
- The branch `adaptive-layout` is pushed after each step, so the app can be tried while the next one is built. There
  is no pull request yet.
- al1 step 1 is built: the route API in `src/view/shell/ShellNavigationPorts.h`, as adapters on today's model
  (`ShellHost::OpenChat`, `ShowPage`, `OpenContacts`; tests in `tests/shell_routes_test.cpp`):
  - `open_chat(thread, tab)`: the tab shows, its stack goes back to its list, the chat opens (Settings and Contacts
    hold no chats: Chats). Call it before the chat model takes the thread.
  - `show_page(spec)`: a list pick. The wide layout shows a primary pane's page beside the list (the earlier pick's
    owner hears it go); elsewhere it is pushed. Its id works with `has_transient` and `close_transient`.
  - `push_page(spec)`: a page over what shows.
  - `open_contacts()`: the Contacts tab, or the list pushed on the phone.
  - Settings sections are list picks too (`show_page("settings_section")`), and a row's page is pushed over the
    section (`push_page("settings_page")`), as are Storage's Manage and items pages; the local backs they used went.
  - Snapshot facts in place of layout reads: `chat_shows`, `home_shows_widgets`, `TabShown`,
    `PageShows`.
  - Going to the phone layout drops the wide column's page without a notice: the owner's layout-change code pushes it
    again, as today, until step 3.
- Step 2 is in: the people picker, Settings, Contacts and Chat take the routes and the snapshot facts, plus
  `touch_platform` (one flow per platform). A Settings section goes by its own back however it goes.
- Step 3 is built: the wide layout runs on the tabs' stacks.
  - The detail column shows the shown stack's top (`ShellLayout::ColumnKey`): the chat, a pushed page with its back
    (`ShellLayoutRml::ColumnPage`; a list's pick has none), the settings section, else Home's first page or the empty
    state. `primary_pane_key`, `set_primary_pane`, `clear_primary_pane`, `open_compact_chat` and the full-window
    pushed layer are gone; `close_compact_chat` is `close_chat`.
  - Tabs keep their stacks on wide; a second pick of AI empties Home's stack. `ClearTabContext` is only the profile
    reset's, and runs each section's back.
  - A layout change keeps every stack. The shell maps the Contacts tab and the phone's contacts page onto each other;
    the contacts controller only marks its views changed.
  - The ask-AI side panel closed whenever the column stopped showing the chat; since 2026-12-24 there is no side
    panel (a chat's AI mode instead).
- al2 step 1 is built: the widths (DESIGN § 2).
  - `ShellLayout::ApplyWindowWidth`: the rail from 600dp (`ShellState::rail`), the column beside the 64dp rail split
    from 700dp (`column_layout`, `column_width_dp`), each edge with the 8dp hysteresis. `ForDevice`, the iPad's 900dp
    rule and `compact_breakpoint_dp` are gone.
  - 600–763dp: the rail beside a stacked column (`ShellLayoutRml::ShellRoot` puts the stack's layers in
    `#shell-stacked-column`). The stacked slides and the swipe back measure the column, not the window.
  - The Contacts tab is the rail's (`ShellLayout::ContactsTabShown`); the shell maps it onto the capsule's contacts
    page when the rail comes or goes, not when the column changes.
  - One list of tabs for the capsule and the rail (`nav_rail.rml`; Contacts is `capsule="no"`). The rail is 64dp in
    every layout, and the capsule's icons stay 22dp.
  - The leftovers moved here from al1 (the QR sides, `CallRowInputs.wide`, `DropPaneContains`,
    `OpenChatSwitchesToChats`) read the column's presentation, which is what they need. The group info's `compact`
    port is gone (Hongwei 2026-12-24): the chat header pushes the group's or the person's page in every layout. The
    contacts view's `compact_layout` was read by nothing and is gone.
  - Kept on the column's presentation for now: the sheets and cards, the action sheet and the menu, and the phone or
    desktop look (`shell-body--capsule` / `--wide`). The terms put the first two on capsule or rail and the look on the
    platform; al3 sorts these out with the views.
  - Tests: `ShellLayoutWidthsTest`, and in `tests/wide_column_page_test.cpp` the rail beside a stacked column and the
    Contacts mapping through window resizes.
- al2 step 2 is built: the code takes the terms' names. `LayoutMode` {Compact, Expanded} is `ColumnLayout`
  {Stacked, Split}; the field and the window binding are `column_layout` ("stacked" / "split"); the layout-change hooks
  are `OnLayoutChanged` / `SetOnLayoutChanged`. The rail is `ShellState::rail`. Prose that still says "compact" or
  "the wide layout", and docs/ui, change with al3 and al4.
- al3 is built: one view per piece.
  - The shell puts the column's class on everything the views mount in (`#shell-columns`: `column--narrow` /
    `column--wide`; the list pane adds `column--list`), and the window model has `pointer` (on a computer).
  - One view now: forward_progress, group_list, news_reader, picture_send, people_picker, contacts, contact_detail,
    ai_list (the phone drawer and the split column's list; it was `ai_drawer` and `ai_list_wide`), settings. Their
    `_wide` files and catalog entries are gone; their split-column rules moved from rail.rcss into
    components.rcss under `.column--wide`.
  - A part whose place differs by width is written twice and `.only-narrow` / `.only-wide` show one (DESIGN § 4).
  - The people picker's Forward to card takes its look from the modal frame it is in (`.shell-modal-stage
    .people-picker`); what is about to be sent is one include (`people_picker_preview.rml`) placed twice. The
    controller still asks for the modal card on a computer (`ViewOnDesktop`); the shell takes that choice (by the
    top level, DESIGN § 5) when the sheets move off the column's presentation.
  - Fixes on the way: the shell set `desktop_computer` only before `Initialize` reset its state, so a computer's link
    page never put Paste before Scan; the blocked list's large title was hidden in a split column page (al1).
  - The contacts list and the contact page dropped the parts no layout showed: the list's own header and field search,
    the rows' badges, unread count and account line; the page's older desktop blocks (a second name field, the
    directory lines, the conversations, Message). Their model bindings stay until the present side is next touched.
    home.rml's own desktop AI list, hidden everywhere since the list column came, went too. The AI list column now has
    the Chats list's thin desktop scrollbar.
  - Settings is two views, the stack's two kinds of entry: `settings` (the home, the tab's first page; it was also
    `settings_wide`) and `settings_detail` (a section and the page a row opens from it). Stacked, ShellHost mounts
    `settings_detail` into the home's slot (`MountNavContent`), so the section and its page are laid over the home as
    before; in a split the slot stays empty and the detail column has it. The section has one mount,
    `#settings-section-mount` (it was `-sheet` and `-pane`): `SettingsModel` and `SettingsController` (present) lost the
    sheet/pane choice. The home's older desktop list (identity row, Preferences) was hidden everywhere and went, with
    its CSS. Later the section and its page became pushed pages of their own (`settings_section`, `settings_page`),
    and the home's slot went.
  - The settings sections lost `settings-phone-only` / `settings-desktop-only` / `settings-wide-too`. A part that
    differs by width takes `.only-narrow` / `.only-wide`; one that differs by how the person points takes
    `.only-touch` / `.only-pointer`, from the shell's new `input--touch` / `input--pointer` class on `#shell-columns`
    (`desktop_computer`). The AI preset's chooser button and select now follow the input, not the width. My profile is
    the phone's rows everywhere: its older desktop parts (the nickname field, copy / share / QR, the share hint, the
    auto-renew card, the notes pad) went, with their CSS; the Me card on the home keeps copy / share / QR. Their model
    bindings (`on_profile_nickname_commit`, `toggle_profile_qr`, `profile_qr_svg_rml`, `profile_show_qr`, …) stay
    until the present side is next touched. One test holds every `only-*` part hidden in the other width or input.
  - The composer is one view: `composer_wide` merged into `composer.rml`. The chat's composer bar keeps both rows: the
    narrow one (the round plus, voice mode with its hold or click bar, the phone's microphone) is `.only-narrow`, the
    wide one (the leading plus, the "Enter to send" hint, the camera in the pill, the click-to-record microphone and
    its live pill) `.only-wide`; the Home card is the narrow structure in either width under its own rules. Parts no
    place showed went (the old desktop's leading microphone / keyboard pair, the pill's paperclip, the classic icons).
    The split's composer rules key on `.shell-pane-composer .prompt-composer` instead of `.prompt-composer--wide`.
  - The `only-*` rules name the shell root by its id (`#shell-columns`): a class-only rule such as
    `.shell-chat-overlay .prompt-composer-row .prompt-voice-toggle-btn--end` outweighed them and showed the wide
    microphone in the phone's chat. The guard test tries every marked part in a settings page and in a composer row.
  - The rail beside a stacked column (AL003) stays over it: the column is a stacking context (z-index 0) and the rail
    one above, so a page a push slides left goes under the rail.
  - The chat is one view: `chat_wide` merged into `chat.rml`, and its header is one view too, `chat_bar.rml`. Stacked,
    the stack bar mounts it as before; a split mounts it in the chat page's header strip (`.chat-header-strip
    .only-wide`, `#pane-bar-chat`; ShellHost::MountPaneBodies mounts a page's `<key>_bar` there when the page has the
    place). The bar's search and Ask AI keys are `.only-wide`, the AI conversation's new-conversation key
    `.only-narrow`; the phone bar's rules name the stack bar (`.shell-stack-bar .chat-bar`) so they stay out of the
    strip. The split's call slot and the message hover bar are `.only-wide` parts of the page; every row now carries
    the hover wrapper, and the phone's rows carry the hidden bar too.
  - `ViewCatalog::KeyForLayout` is gone: no view has a `_wide` copy (a test holds it).
  - The look follows the display (AL008, Hongwei): the shell's root is `shell-body--capsule` / `shell-body--rail` from
    the top level (it was `--compact` / `--wide` from the column), and `wide.rcss` is `rail.rcss`
    (`scripts/ui/gen_rail_phone_rules.py`). What goes over the window follows the top level too: the page sheet with
    the capsule and the modal card with the rail (`PaneSpec::modal`), the full-screen pages (scanner, photo viewer,
    picture preview), the action sheet or the menu (`ContextMenuHost`), the PIN gate's phone form. So a window of
    600–763dp, the rail beside a stacked column, now has the rail's look and its layers; the picture preview's tray
    spans the stacked column there. The people picker's Forward to asks for `modal` in every layout (it asked on a
    computer only); the capsule's sheet ignores it.
  - The result pill and the banner (`ShellFeedback`: one short pill at a time and no top banner with the capsule) and
    the status bar (`ShellStatusbar`) follow the top level too; beside the rail the stacked column's pill centres on
    the column. The status bar is the rail's with a pointer (Hongwei: the width gives it room, the pointer makes it
    usable, the node decides its node parts); it runs under a home indicator and a keyboard covers it.
  - Still on the column: the QR sides (present, its owner's next touch). Rules in rail.rcss that are the input's move
    under `input--pointer` over time (AL008).
- al4 is built: the docs.
  - docs/ui/WINDOW_SHELL.md speaks the one model: the terms (moved here from DESIGN), the widths, one stack in two
    presentations, the routes, the layers by the top level, the views and the looks (AL008); its sections no longer say
    expanded or compact, the 768dp switch, `SetPrimaryPane` or the pushed layer over the window.
  - docs/ui/UI_DESIGN_SYSTEM.md: the widths, the rail's rules, menus and pickers by display or input.
  - projects/nav-stacks DESIGN § 7 (the wide layout) is marked superseded.
- Hover and the right click follow the input (DESIGN § 4, § 5): the message hover bar is `.only-pointer` and its rules
  key on `#shell-columns.input--pointer` (moved from rail.rcss to components.rcss), so a narrow window with a mouse has
  it and a tablet's split by touch does not; the transcript's scrolling mark follows it
  (`TranscriptScrollBox::HasHoverBar`). The contacts row's hover buttons are the pointer's too, and its row menu opens
  on a right click only: the provider refuses a touch's long press (the controller offers the actions in every layout
  since al1, so a long press on a contact row opened them).
- Left for later: the rail.rcss rules that are the input's (density, scrollbars, row hovers), the input detected
  instead of taken from being on a computer, and the open questions of DESIGN § 7. Every row still carries the hover
  bar's markup, hidden by touch.

## One page mechanism (Hongwei 2026-12-24)

A pushed page should be the same thing in both layouts; only where it sits differs (the window under the stack bar,
or the detail column). Today it is two: `ShellLayoutRml::TransientPage` (phone: a `shell-layer-compact` layer, its
title, back and items in the stack bar from the `<key>_bar` view) and `ShellLayoutRml::ColumnPage` (wide: a back-only
strip, the page's own header for its title and buttons). Pages' look and scroll are written as phone-only rules under
`.shell-layer-compact` (about 650 selectors in components.rcss and colors.rcss.tmpl), so a page pushed on wide loses
them (Me → Profile: white edges, no touch scroll).

- Doing now (pp-dude #1166): one page frame from both (`shell-page`), and the look and scroll of the pages that change
  there (Settings pages, the group's and the person's pages, the new group's pages) keyed on the page, not the layout.
- Done in #1166: how a page scrolls is one rule for every page in both layouts (`page-scroll`, docs/ui/WINDOW_SHELL.md
  § How a page scrolls); item 1 below no longer covers scrolling.
- Owed, each its own change:
  1. The rest of the `.shell-layer-compact` page rules, page by page: the page's look under its own class, only the
     phone's geometry (the bar's offset, filling the window) left on the layout.
  2. One bar for both layouts: the column's page gets the stack bar (back, title, the `<key>_bar` items) and the
     pages' wide-only headers go. This changes how wide pages look, so it is shown to Hongwei before it is built.
  3. The group's page gets a layout of its own (Hongwei 2026-12-24: a person's and a group's page are different
     pages, each with its own layout, however alike they look; they share only components: the `cd-*` cards, rows
     and round buttons). Since #1166 its scroller is its own (`group-page-scroll`); its column and header still
     borrow the contact page's classes (`contact-detail-panel`, `contacts-detail-header`, `contacts-header-title`) and
     the phone and split rules written for those.
