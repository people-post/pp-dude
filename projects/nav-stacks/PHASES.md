# Nav stacks — phases

Ordering only; status in [CURRENT_STATE.md](CURRENT_STATE.md). One branch, a commit per step (one PR per project);
every step leaves the app working.

- [x] **nv1 One stack per tab, nothing visible changes.** `ShellState` holds a stack per tab of entries; the chat
  overlay, the pushed pages and the settings section / page become entries; back, the swipe and the page under follow
  the top entry. Tab switches still clear (a chat under a hidden tab waits on its own tab's stack, as before).
- [x] **nv2 Routes and keeping stacks.** Entries get their route; owners load an entry from it when it shows again
  (NV005); the covered snapshots and the picker's return go. A tab keeps its stack (NV002); Contacts is pushed on the
  current stack and the hidden tabs go (NV006); Settings from a hint switches tab (NV007).
- [x] **nv3 The bar layer: back and title** (nv3a the bar and its chevron; nv3b titles; nv3c large titles). One bar
  per stack above its pages: the chevron (from the stack's depth), the small title; titles cross-fade with the slide
  and follow a swipe. Pages lose their own back and title rows. The large title on a stack's first page collapses into
  the bar (NV004).
- [x] **nv4 The bar's buttons and the chat's centre** (nv4a the pages' items; nv4b the chat). Each page's bar items
  (its `<key>_bar` view, design § 3) mounted into the bar; the chat's avatar, name and status as the bar's centre;
  search and forward modes replace the items.
- [ ] **nv5 Scroll states and the tab bar** (nv5a the material and scroll states [x]; nv5b the tab bar). The bar's
  material and fade move into it from the pages; hide-on-scroll and frosting read the top page's scroller and set the
  bar; the tab bar per page (NV008).
- [ ] **nv6 Sheets with steps.** The people picker (choose → name the group) and any other sheet with steps gets its
  own stack and bar inside the sheet.

Each step updates docs/ui/WINDOW_SHELL.md for what it changes.
