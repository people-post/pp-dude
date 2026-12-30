# Node on this computer — decisions

Ids `NC…`. Status per entry; a later entry amends or supersedes an earlier one.

## NC001 — The app runs pp-node-plus as a process of its own

**Status:** Proposed (2026-12-29).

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

## NC003 — One node per computer

**Status:** Proposed (2026-12-29).

While the app's node runs, the app's own mesh role on that computer is Client; the node does what the app's Node role
did. A second group on the same computer is the same node with other invites.

**Why:** two nodes on one computer would compete for its ports and its reach, and show members two identities for one
machine.

## NC004 — The app claims the node it starts

**Status:** Proposed (2026-12-29).

The app hands the node a one-time claim secret in a file only this user can read and claims it over loopback with
CLAIM.md's `claim`: the person owns it from the first minute. No code, no QR.

**Why:** the claim already exists for a home node (HN005); on one computer, handing it over by hand would only add a
step for people this is meant to spare.

## NC005 — It keeps the computer awake on power, and pauses on battery by default

**Status:** Proposed (2026-12-29).

While it serves and the computer is on power, the node asks the system not to sleep. On battery it pauses unless the
owner chose **Keep serving**. It says plainly that a closed lid still sleeps on most laptops.

**Why:** "always on" is the brief, but a laptop's battery is the person's, and a promise the system won't keep (lid
closed) is worse than saying so.

## NC006 — Windows with Linux and macOS, from the first phase

**Status:** Accepted (Hongwei, 2026-12-29: "Let's consider Windows together, our codes should be close").

pp-node's binaries are built for Windows as for the others; the app's part is the same on all three.

**Why:** many people's always-on computer runs Windows, and pp-node's capabilities already build and test there.

## NC007 — The node's version is the app's

**Status:** Proposed (2026-12-29).

The app's package carries `pp-node-plus` built from the pp-node tag it pins; updating the app updates the node, which
restarts at a quiet moment.

**Why:** one thing to update for people who would not update a node; the app and the node it starts always speak the
same versions.

## NC008 — Invited people only, with limits

**Status:** Proposed (2026-12-29).

A node on this computer registers invited people only. Disk quota: 20 GB or a tenth of the free disk, whichever is
smaller; bandwidth as pp-node sets it for a home node. The circuit and media relay for others follow the mesh's volunteer rules.

**Why:** a home computer and a home connection are the person's; strangers and payment can come later by their own
decision.

## NC009 — A group's node ends by itself and leaves nothing behind

**Status:** Proposed (2026-12-29). The grace (24 hours) is an open question.

At the end time members are told, new messages are refused, what members have not fetched is kept for a grace, then
the members' data is deleted and the node stops. The owner can extend, or turn it into **Keep running at home**.

**Why:** a temporary network should not leave other people's data on someone's laptop.

## NC010 — Members' apps know when the node is away

**Status:** Proposed (2026-12-29). Needs pp-node and pp-cpp-comms.

A node that sleeps, pauses or stops says so in a way members' apps read, so they use another way at once rather than
waiting on it.

**Why:** a computer at home sleeps and restarts; a member's message must not wait on a node that is known to be away.
