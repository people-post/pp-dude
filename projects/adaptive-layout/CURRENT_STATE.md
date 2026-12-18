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
- Next: step 2, the controllers move to the routes (present).

Until al1 ends, the code is as § 1 of [DESIGN.md](DESIGN.md) describes. [WINDOW_SHELL.md](../../docs/ui/WINDOW_SHELL.md)
is the reference for what runs.
