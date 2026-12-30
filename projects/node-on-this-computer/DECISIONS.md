# Node on this computer — decisions

Ids `NC…`. Status per entry; a later entry amends or supersedes an earlier one.

## NC001 — The app runs pp-node-plus as a process of its own

**Status:** Proposed (2026-12-29). pp-node agrees with the shape.

On this computer the node is the `pp-node-plus` binary, started and stopped by the app, running whether or not the
app's window is open. The app links no plus service.

**Why:** the node holds members' mail under its terms, so it has to outlive the window and the app's updates; other
people's data and the node's keys stay out of the person's process; the app keeps linking pp-node's hosting library
only (MB008), and which services are in plus stays pp-node's build decision.

## NC002 — One node, two uses

**Status:** Accepted as the brief (Hongwei, 2026-12-29: an always-on computer, desktop or laptop; a group with a
temporary need for a working network, hours to days; people who would not operate a separate node, much longer). The
shape (one node, two starts) Proposed.

**For a group, for a while** and **Keep running at home** are two ways to start the same node with different settings
(end, price, members), not two features. One can become the other.

**Why:** the two differ in how long and who joins, not in what runs; one node keeps one set of code, one status, one
page.

## NC003 — One node per OS user

**Status:** Proposed (2026-12-29).

While the app's node runs, the app's own mesh role for that user is Client; the node does what the app's Node role
did, and stays one while the node is paused or asleep. A second group is the same node with other invites. Each OS user on a computer can run their own node, so the
app picks free ports for it the first time and keeps them, and the node's status route needs its token.

**Why:** two nodes for one person would compete for the computer's ports and reach, and show members two identities;
per-user, with no admin rights, is what lets people start one at all.

## NC004 — The app claims the node it starts

**Status:** Proposed (2026-12-29); the way amended by pp-node's read.

The node the app starts writes its claim code (the text its QR code holds) to a file only this user can read; the app
reads it as it would a scan and claims over Amp with CLAIM.md's `claim_request` / `claim`. The person owns it from the
first minute. No code to copy, no QR to scan. The app also makes the node's PIN and status token and keeps them in
files only this user can read (mode on Linux and macOS, ACL on Windows).

**Why:** the claim already exists for a home node (HN005) and the app already reads claim codes; on one computer,
handing it over by hand would only add a step for the people this is meant to spare.

## NC005 — It keeps the computer awake on power, and pauses on battery by default

**Status:** Proposed (2026-12-29).

While it serves and the computer is on power, the node itself asks the system not to sleep, so it holds with the app
closed. On battery it pauses unless the owner chose **Keep serving**. It says plainly that a closed lid still sleeps
on most laptops.

**Why:** "always on" is the brief, but a laptop's battery is the person's, and a promise the system won't keep (lid
closed) is worse than saying so.

## NC006 — Windows with Linux and macOS, from the first phase

**Status:** Accepted (Hongwei, 2026-12-29: "Let's consider Windows together, our codes should be close").

pp-node's binaries are built for Windows as for the others; the app's part is the same on all three.

**Why:** many people's always-on computer runs Windows, and pp-node's capabilities already build and test there.

## NC007 — An app release is a node release

**Status:** Proposed (2026-12-29). Whether it is also a pp-node product release is Hongwei's (DESIGN § 9 question 2).

The app's package carries `pp-node-plus`, built on the app's set; updating the app updates the node, stopped and
started again at a quiet moment. The DG012 proof record for the app's set covers the node's suite, and every gate of a
node product release applies to such an app release (store format moves; what the node starts doing for strangers at
upgrade). The app-run mode writes out every setting for strangers rather than inheriting a default. A node whose store
is newer than the app's binary refuses to start, and My node says to update the app.

**Why:** one thing to update for people who would not update a node; the app and the node it starts always speak the
same versions.

## NC008 — Invited people only, with limits

**Status:** Proposed (2026-12-29).

A node on this computer registers invited people only. Disk quota: 20 GB or a tenth of the free disk, whichever is
smaller, as the store's `quota_bytes` with a `disk_reserve_bytes`; the store's read limits as pp-node's preset sets
them. The circuit and media relay for others follow the mesh's volunteer rules.

**Why:** a home computer and a home connection are the person's; strangers and payment can come later by their own
decision.

## NC009 — A group ends with its members' registrations, set to delete their data

**Status:** Proposed (2026-12-29); amended by pp-node's read. The grace is an open question.

A group's end is the end of its members' registrations (`expires_at`), then pp-node's per-account grace; after it the
node deletes each such member's data in every service. Other groups and home members on the node go on. A node that
only ever served one group also ends as a node: the owner's end notice at the same time, and after the last grace it
stops and says "Ended". The owner can extend a group, or turn its members into home members.

Members' screens say "set to delete at the end", never a promise: they can't check what a node on someone else's
computer keeps. Owners' and members' screens say once what the owner can see (who is in the group and since when,
addresses on direct links, when each is online and sends, sizes, who is on a call through it and how long; not
content).

**Why:** a temporary network should not leave other people's data on someone's laptop, and one group's end must not
take another's data with it; and the app promises members no more than it can keep.

## NC010 — Silence is the base case; a planned absence is a hint

**Status:** Proposed (2026-12-29); worded by pp-node's read. Needs pp-node, then pp-cpp-comms and pp-cpp-realtime.

Members' apps do the right thing on plain silence, as for any relay; a node that crashed, lost power or slept says
nothing, and a failed dial finds it, as today. Before a planned pause, stop, or a sleep the system gives notice of,
the node may say it is away, which only makes members' apps turn sooner; if it goes into an offer or a status other
apps read, it is a contract change through pp-specs. A node back from sleep must be found again within a stated time.

**Why:** a computer at home sleeps and restarts; a member's message must not wait on a node that is known to be away,
and no node can announce an absence it didn't see coming.
