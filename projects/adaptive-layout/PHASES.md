# Adaptive layout — phases

One branch and one draft pull request for the project, with a commit per step. The build starts after the 1.2 cut
settles. The view/present seam (AL006) is agreed before al1.

| Phase | What | Decisions |
|---|---|---|
| al1 | **One model in the rail layout.** The wide layout uses the tab's `NavStack`: the main pane is the stack's top, pushed pages open in the detail column, and tabs keep their stacks. Features open routes. `ClearTabContext`, the conversion on a mode change, and the controllers' layout branches go. The window switch stays at 768dp for this phase. | AL002, AL004, AL006 |
| al2 | **The widths.** The window switches capsule/rail at 600dp, and the tablet rule and `ForDevice` go. The column picks split or stacked from its own width (700dp), with hysteresis. The rail gets the stacked presentation for 600–763dp. One tab list feeds the capsule and the rail. The code takes the terms' names: `LayoutMode` becomes Capsule / Rail, a column says Split / Stacked. | AL001, AL003, AL007 |
| al3 | **One view per piece,** one merge per commit, smallest first: forward_progress, group_list, news_reader, picture_send, people_picker, contacts + contact_detail, the AI list (with home.rml's desktop list and the drawer's rows), settings (settings_wide + settings_detail into settings, the sections' classes), composer, chat. `KeyForLayout` goes with the last. | AL005 |
| al4 | **Docs:** WINDOW_SHELL.md for the one model, the widths and the terms (moved from DESIGN), UI_DESIGN_SYSTEM's wide rules, and nav-stacks DESIGN § 7 marked superseded. | — |

al1's commits, in order, on the branch:

1. The route API (`ShellNavigationPorts`): `open_chat(thread, tab)`, `show_page`, `push_page`, `open_contacts`; Settings
   sections stay local backs. The snapshot says what shows (`chat_shows`, `side_panel_fits`, `home_shows_widgets`,
   `TabShown`, `PageShows`). On today's model, as adapters (view).
2. One commit per controller, each with its present tests: Contacts, Settings, Chat, then PeoplePicker (present, by the
   present layer's owner).
3. The old model goes: `set_primary_pane`, the full-window pushed layer, `ClearTabContext` and the conversion in
   `OnLayoutModeChanged`. The view side is finished (view).

Each phase leaves both layouts working, with the full ctest and the lint job green. Tests that read a `_wide` view move
to the merged view in the same commit.
