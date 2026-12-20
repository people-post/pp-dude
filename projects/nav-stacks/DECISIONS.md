# Nav stacks — decisions

Ids `NV…`. Status per entry; a later entry amends or supersedes an earlier one.

## NV001 — One bar per stack, above its pages

**Status:** Accepted (Hongwei, 2026-12-17)

On phones a navigation stack owns one bar, drawn above its pages. A page pushed onto the stack draws no bar: it
describes what the bar shows, and the bar changes with the page on top. There is no bar over the whole app: each tab's
stack has its own, and a sheet with steps inside it has its own.

**Why:** a bar inside each page leaves with its page, so a back or a menu press was never seen (#1097 holds the click
for the press as a patch); the bar's markup is copied across about twenty views; iOS has a bar per navigation stack.

## NV002 — A tab keeps its stack

**Status:** Accepted (Hongwei, 2026-12-17)

Leaving a tab and coming back shows the pages it had, as iOS does. Today a tab switch clears the pushed pages and closes
the chat (except a chat left open under Contacts or Me).

**Why:** the person comes back to where they were; it is what an iOS user expects.

## NV003 — Back is a chevron only

**Status:** Accepted (Hongwei, 2026-12-17)

The back button is the round chevron, with no title of the page it returns to.

## NV004 — Large titles only on a stack's first page

**Status:** Accepted (Hongwei, 2026-12-17)

The first page of a tab's stack (Chats, Me; Home has none, NV009) has the large title that collapses into the bar's small title as it
scrolls. Every pushed page has a small centred title in the bar (or the chat's own centre) and no large title.

**Consequence:** the blocked list and Groups lose the 28dp large title in their content (the settings pages already
have a small centred title); the pushed pages with no title today (a contact, group info) get one in the bar. Kenneth
to check the look (design § 5).

## NV005 — Each entry can be shown again from its route

**Status:** Accepted (Hongwei, 2026-12-17)

A stack entry keeps its route (the view and what it shows: a thread id, a contact id, a settings section and page),
not a live model. When an entry comes back on the screen (a pop, a tab switch back, the page under a swipe), its owner
loads it again from the route. Views keep one model each.

**Why:** with NV002 two tabs can each hold a chat or a contact page, and one view has one model. #1090's covered
snapshots (`ContactsController`) and the picker's return to the member list are the same thing done per owner; one rule
replaces them.

## NV006 — Contacts is a page pushed on the current stack

**Status:** Accepted (Hongwei, 2026-12-17)

Contacts stops being a hidden tab: an invite, the avatar or "Contacts" elsewhere pushes it onto the stack of the tab
the person is on, and its back is the stack's back.

**Why:** a hidden tab with a back to the tab it came from is a push in all but name (`tab_before_hidden_`, the
HiddenTab dismiss target, the chat kept under it). As a push it needs none of that.

## NV007 — Something that leads to Settings switches to the Me tab

**Status:** Accepted (Hongwei, 2026-12-17)

A hint in a chat or the AI that opens a settings page switches to the Me tab with that page pushed on its stack. The
chat stays on the Chats stack (NV002), so the Chats tab returns to it; Settings home has no back to the chat any more.

**Why:** with stacks kept, the special back from Settings to a chat under it is not needed.

Settings is a top-level tab (Hongwei, 2026-12-17): its first page has no back of any kind. The system back there is
the platform's, as on AI and Chats; it no longer goes to Chats.

## NV008 — The page says whether the tab bar shows

**Status:** Accepted (Hongwei, 2026-12-17)

Each page's description says whether the tab bar shows over it. As today: hidden on a chat (its composer is at the
bottom), shown over the other pushed pages (today it is drawn above the pushed pages of Home, Chats and Me, z 35, and
not on the Contacts pages).

**Amended (Hongwei, 2026-12-19):** Settings shows the tab bar on its first page only, as Chats does on its list: a
section, or any page pushed over Settings, hides it.

**Amended again (Hongwei, 2026-12-19):** the tab bar shows on each tab's first page only. A chat or any page pushed on
a tab hides it, on Home and Chats too; a page no longer says whether it shows.

## NV009 — Home has no title

**Status:** Accepted (Hongwei, 2026-12-17)

Home's bar shows its menu (left) and, on the dynamic Home, its edit button (right), and no title, small or large. The
minimal Home's small title (`nav.home`) goes.

**Why:** Home is the AI's page; the tab bar already names it, and its small title did not show on phones anyway (it
appears only when a large title collapses, and the minimal Home has none).
