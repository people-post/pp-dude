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
- Step 3, the plan (view, one commit with its tests):
  - The wide column shows the shown stack's top: the chat, a page (with a back, except a list pick at the bottom),
    the settings section, else the tab's first page (Home) or the empty state. `ShellLayout::ColumnKey` replaces
    `primary_pane_key`; `set_primary_pane`, `clear_primary_pane`, the column-page adapter and the full-window pushed
    layer go.
  - Routes act the same in both layouts; `open_compact_chat` goes and `close_compact_chat` becomes `close_chat`.
  - Tabs keep their stacks on wide; `ClearTabContext` stays only for a profile reset.
  - A layout change keeps every stack. The shell maps the Contacts tab and the phone's contacts page onto each other
    (the list and what is over it move between the Contacts stack and the shown stack), and the contacts controller's
    layout code goes; it asks the shell whether a contacts page is open.
  - The view-side leftovers: the QR sides, the contacts view's `compact_layout`, `CallRowInputs.wide`, the group info's
    `compact` port, `DropPaneContains`, `OpenChatSwitchesToChats`, Home's `set_primary_pane("home")`.

Until al1 ends, the code is as § 1 of [DESIGN.md](DESIGN.md) describes. [WINDOW_SHELL.md](../../docs/ui/WINDOW_SHELL.md)
is the reference for what runs.
