# Adaptive layout — current state

2026-12-18:
- The design is accepted (AL001–AL007, Hongwei).
- The view/present seam (AL006, DESIGN § 5) and al1's commit order are agreed with the present layer's owner.
- Work stays on the local branch until a milestone; nothing is pushed.
- al1 step 1 is built: the route API in `src/view/shell/ShellNavigationPorts.h`, as adapters on today's model
  (`ShellHost::OpenChat`, `ShowPage`, `OpenContacts`; tests in `tests/shell_routes_test.cpp`):
  - `open_chat(thread, tab)`: the tab shows, its stack goes back to its list, the chat opens (Settings and Contacts
    hold no chats: Chats). Call it before the chat model takes the thread.
  - `show_page(spec)`: a list pick. The wide layout shows a primary pane's page beside the list (the earlier pick's
    owner hears it go); elsewhere it is pushed. Its id works with `has_transient` and `close_transient`.
  - `push_page(spec)`: a page over what shows.
  - `open_contacts()`: the Contacts tab, or the list pushed on the phone.
  - Settings sections stay `push_local_back("settings_detail", …)` in every layout; the wide layout shows the section
    in the primary pane and clears it when the section goes.
  - Snapshot facts in place of layout reads: `chat_shows`, `side_panel_fits`, `home_shows_widgets`, `TabShown`,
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
    the contacts controller only follows the view hint.
  - The ask-AI side panel closes whenever the column stops showing the chat (one check before each layout sync).
- Moved to al2, where a column is split or stacked of its own: the QR sides, the contacts view's `compact_layout`,
  `CallRowInputs.wide`, the group info's `compact` port, `DropPaneContains`, `OpenChatSwitchesToChats`.
- Next: al2, the widths.

Until al2 ends, the widths are as § 1 of [DESIGN.md](DESIGN.md) describes. [WINDOW_SHELL.md](../../docs/ui/WINDOW_SHELL.md)
is the reference for what runs.
