# Nav stacks — phases

Ordering only; status in [CURRENT_STATE.md](CURRENT_STATE.md). One branch, a commit per step (one PR per project);
every step leaves the app working.

- [ ] **nv1 One stack per tab, nothing visible changes.** `ShellState` holds a stack per tab of entries (route + page
  description); the chat overlay, the pushed pages and the settings section / page become entries; one push, pop,
  swipe and squeeze path (the page under is the entry under). Contacts pushed on the current stack (NV006). Tab
  switches still clear, so this step changes no behaviour.
- [ ] **nv2 Routes and keeping stacks.** Owners load an entry from its route when it shows again (NV005); the covered
  snapshots and the picker's return go. A tab keeps its stack (NV002); Settings from a hint switches tab (NV007).
- [ ] **nv3 The bar layer: back and title.** One bar per stack above its pages: the chevron (from the stack's depth), the
  small title, the bar's material and fade; titles cross-fade with the slide and follow a swipe. Pages lose their own
  back and title rows. The large title on a stack's first page collapses into the bar (NV004).
- [ ] **nv4 The bar's buttons and the chat's centre.** Each page's bar items (its view's bar block, design § 3) mounted
  into the bar; the chat's avatar, name and status as the bar's centre; search and forward modes replace the items.
- [ ] **nv5 Scroll states and the tab bar.** Hide-on-scroll and frosting read the top page's scroller and set the bar;
  the tab bar per page (NV008).
- [ ] **nv6 Sheets with steps.** The people picker (choose → name the group) and any other sheet with steps gets its
  own stack and bar inside the sheet.

Each step updates docs/ui/WINDOW_SHELL.md for what it changes.
