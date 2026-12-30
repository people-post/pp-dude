# Node on this computer — decisions

Ids `NC…`. Status per entry; a later entry amends or supersedes an earlier one.

## NC001 — The app runs pp-node-plus as a process of its own

**Status:** Proposed (2026-12-29). pp-node agrees with the shape. **Superseded by NC012 and NC013** (2026-12-30): a child
process that lives with the app, and the app links nothing of pp-node.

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

**Status:** Proposed (2026-12-29); stands, except that the app's Node role goes (NC013, NC014).

While the app's node runs, the app's own mesh role for that user is Client; the node does what the app's Node role
did, and stays one while the node is paused or asleep. A second group is the same node with other invites. Each OS user on a computer can run their own node, so the
app picks free ports for it the first time and keeps them, and the node's status route needs its token.

**Why:** two nodes for one person would compete for the computer's ports and reach, and show members two identities;
per-user, with no admin rights, is what lets people start one at all.

## NC004 — The app claims the node it starts

**Status:** Proposed (2026-12-29); the way amended by pp-node's read, then by round 1 (2026-12-30): the child prints
the claim code on a machine-readable line of its output (M3), not in a file.

The node the app starts writes its claim code (the text its QR code holds) to a file only this user can read; the app
reads it as it would a scan and claims over Amp with CLAIM.md's `claim_request` / `claim`. The person owns it from the
first minute. No code to copy, no QR to scan. The app also makes the node's PIN and status token and keeps them in
files only this user can read (mode on Linux and macOS, ACL on Windows).

**Why:** the claim already exists for a home node (HN005) and the app already reads claim codes; on one computer,
handing it over by hand would only add a step for the people this is meant to spare.

## NC005 — It keeps the computer awake on power, and pauses on battery by default

**Status:** Accepted (Hongwei, 2026-12-30: "I agree with the defaults"); the battery choice is the owner's (NC011).
Amended by NC012: the app, not the node, holds the request not to sleep, while the app is open.

While it serves and the computer is on power, the node itself asks the system not to sleep, so it holds with the app
closed. On battery it pauses unless the owner chose **Keep serving**. It says plainly that a closed lid still sleeps
on most laptops.

**Why:** "always on" is the brief, but a laptop's battery is the person's, and a promise the system won't keep (lid
closed) is worse than saying so.

## NC006 — Windows with Linux and macOS, from the first phase

**Status:** Accepted (Hongwei, 2026-12-29: "Let's consider Windows together, our codes should be close").

pp-node's binaries are built for Windows as for the others; the app's part is the same on all three.

**Why:** many people's always-on computer runs Windows, and pp-node's capabilities already build and test there.

## NC007 — The app carries a pp-node release: a candidate in normal builds, a final release in a final one

**Status:** Accepted (Hongwei, 2026-12-30: "For release dependency, I think we can do normal builds based on pp-nodes
release candidates only mandate final release to take node official release.").

The app's package carries `pp-node-plus` from a pp-node release: a release candidate in the app's normal builds, a
pp-node final release in an app final release, which waits for it. The binary is pp-node's release artifact, built on
pp-node's own pins, so the node people run is always a pp-node release under pp-node's release gates; the app's set
and its DG012 proof cover only the hosting library it links, pinned at the lib-v the carried release names. The app
and its node meet only on the wire: an app works beside the node release it carries and the one before it. Updating the app updates the node, stopped and started again at a quiet
moment. The app-run mode writes out every setting for strangers rather than inheriting a default. A node whose store
is newer than the app's binary refuses to start, and My node says to update the app.

**Why:** one thing to update for people who would not update a node; the node they run is one pp-node released and
stands behind, while the app's day-to-day builds need not wait for a final node release.

**Amended by NC013 and NC016** (2026-12-30): the app links nothing, so there is no hosting library, lib-v pin or
DG012 proof; the app's CI builds the binary from source at the carried tag. The strangers line is gone (NC008).

## NC008 — Invited people only by default, with limits

**Status:** Accepted (Hongwei, 2026-12-30: "I agree with the defaults"; and "I'd like to put invite people only or allow strangers also something user can change in settings, with default to invite people only."). Who can join and the
space for members are the owner's to change (NC011). **Amended** (Hongwei, 2026-12-30: "I'm not intended to make new
features in pp-node unless we have to"; by "strangers" he meant existing services with free tiers, like DHT): no
open registration; who can join is not a setting. Helping strangers is the **Help the network** preset (NC014,
NC015).

A node on this computer registers invited people only, unless its owner lets in people they don't know: a home node
only, said once with what it costs (the computer's address public, strangers' data on its disk, strangers connecting),
each thing it turns on stated in the config (DESIGN § 9), free within the free pool, the same per-person limits.
Turning it off unlists the node at once and takes no one new; those in stay until their registration ends. Charging
strangers is a later step that returns to Hongwei. Disk quota: 20 GB or a tenth of the free disk, whichever is
smaller, as the store's `quota_bytes` with a `disk_reserve_bytes`; the store's read limits as pp-node's preset sets
them. The circuit and media relay for others follow the mesh's volunteer rules.

**Why:** a home computer and a home connection are the person's: closed is the safe start, and opening it is theirs
to choose.

## NC009 — A group ends with its members' registrations, set to delete their data

**Status:** Accepted (Hongwei, 2026-12-30: "I agree with the defaults"); amended by pp-node's read. The grace is 24
hours by default and the owner's to change (NC011). **Amended** (2026-12-30, the trims): in the first version the
owner ends a group from the app (the revoke, at once or with a grace); the scheduled revoke is later (DESIGN § 11).

A group's end is a revoke of the group's members, scheduled at the end time (pp-node's proposal): a revoked account
takes nothing new and collects what waits for it for the grace, and after it the node deletes that member's data in
every service. The schedule is the owner's revoke with a time, a signed call over Amp (a pp-specs contract): it
survives a restart and a sleep, is carried out at wake before the node serves anyone, and extending is a new signed
call that replaces the time. A registration's own end can't serve: a member's renewal or a new
registration gives another 90 days whatever the invite's end, and no owner call moves a member's end. Other groups and home members on the node go on. A node that
only ever served one group also ends as a node: the owner's end notice at the same time, and after the last grace it
stops and says "Ended". The owner can extend a group, or turn its members into home members.

Members' screens say "set to delete at the end", never a promise: they can't check what a node on someone else's
computer keeps. Owners' and members' screens say once what the owner can see (who is in the group and since when,
addresses on direct links, when each is online and sends, sizes, who is on a call through it and how long; not
content).

**Why:** a temporary network should not leave other people's data on someone's laptop, and one group's end must not
take another's data with it; and the app promises members no more than it can keep.

## NC010 — Silence is the base case; a planned absence is a hint

**Status:** Proposed (2026-12-29); worded by pp-node's read. The planned-absence hint is later (2026-12-30, the trims);
silence as the base case stands.

Members' apps do the right thing on plain silence, as for any relay; a node that crashed, lost power or slept says
nothing, and a failed dial finds it, as today. Before a planned pause, stop, or a sleep the system gives notice of,
the node may say it is away, which only makes members' apps turn sooner; if it goes into an offer or a status other
apps read, it is a contract change through pp-specs. A node back from sleep must be found again within a stated time.

**Why:** a computer at home sleeps and restarts; a member's message must not wait on a node that is known to be away,
and no node can announce an absence it didn't see coming.

## NC011 — The owner can change the key defaults

**Status:** Accepted (Hongwei, 2026-12-30: "I'd like to some of them, especially key knobs for user so they can still
have chance to change"). **Amended** (2026-12-30): the list is DESIGN § 8; backup, starting before anyone logs on,
extending a group's node and who can join are gone with the trims.

My node → **Settings** lets the owner change, each from its default: on battery, on a metered connection, the space for
members, how long a group's data is kept after it ends, extending a group's node, what a backup holds, starting
before anyone logs on, and who can join (DESIGN § 9). A group's end per group, and what the node does for strangers on
the network, are not settings.

**Why:** the defaults suit most people, but the computer, its battery, its disk and its connection are the owner's;
they should be able to decide without a new release.

## NC012 — The node is the app's child process and lives with the app

**Status:** Accepted (Hongwei, 2026-12-30: "Separate process and drop the dependency; person turns helping on").

The app starts `pp-node-plus` when it opens; it ends when the app quits, when the app's pipe closes (M2), the same on
Linux, macOS and Windows. Serving with the app closed is later. Running the node inside the app's process was weighed
and not chosen (DESIGN § 2).

**Why:** the person who would not run a node can leave the app open, and the app's page is the monitor; a separate
process keeps other people's requests out of the process with the person's keys, and keeps a fault in one from ending
the other.

## NC013 — The app links nothing of pp-node

**Status:** Accepted (Hongwei, 2026-12-30, as NC012).

The app's Node role goes. The client setup it takes from pp-node's hosting library today (DHT and directory) moves into
pp-cpp-mesh; the app sets the mesh's `limits` itself. pp-dude drops the pp-node include, pin and DG012 proof, and
pp-node stops cutting `lib-v*` tags.

**Why:** the app used five calls of pp-node's, and two were client setup that belongs to the mesh; one fewer code
dependency, and the app meets the node only on the wire.

## NC014 — Helping the network is the person's choice

**Status:** Accepted (Hongwei, 2026-12-30, as NC012).

Today a desktop app in the Node role relays and lists itself unasked. From the release that carries the node, it
doesn't; the person turns on **Help the network**. The upgrade says once: "This computer was helping the network.
Turn it on here." The setting isn't carried over.

**Why:** the computer and the connection are the person's.

## NC015 — Three presets and five pp-node items

**Status:** Accepted (Hongwei, 2026-12-30: "I agree with all three"; M5: "Yes, add it").

Presets, pp-node's, each with a lab: **Friends**, **Friends, for a while**, **Help the network** (DESIGN § 3). New
pp-node code: M1 Windows binaries with ACL checks; M2 the end with the parent's pipe; M3 the claim code on the output;
M4 the preset files and their labs; M5 `mesh.media_relay_strangers` (`never` | `always`, `always` when unset), the
members' devices always served. Later: the scheduled revoke, graces in hours, staying findable on the direct rung, the
backup and the move, live settings, the node outliving the app.

**Why:** only what the first version needs is new code in pp-node; everything else is existing settings.

## NC016 — The app's CI builds the node from source at a pp-node release tag

**Status:** Accepted (Hongwei, 2026-12-30), the candidate rule included.

The app's CI builds `pp-node-plus` at the carried pp-node tag, standalone on pp-node's pins, per platform, and signs
it. The labs build the node and its tools from the same tag. A pp-node release candidate isn't offered to people
(Hongwei: "RCs publish nothing"): no public prerelease page or packages. A candidate's tag still builds its images,
as today (Hongwei chose this over making the image a separate step). A CI job runs the carried release through the app's calls
in place of the DG012 proof.

**Why:** pp-node's release workflow stays Linux-only, the node people run is built from a pp-node release, and a
candidate stays a test build.

## NC017 — Group calls go through the nodes the person owns or is registered at

**Status:** Accepted (Hongwei, 2026-12-30: "Yes, add it"). The design is pp-cpp-realtime's owner's.

A group call learns, as relay candidates of their own kind (not as directory rows), the nodes the person owns or is
registered at. The app feeds them from its own registrations, never from what a peer says; the ranking, the limits and
the order against listed relays stay pp-cpp-realtime's. It is in the same app release as the node on this computer.

**The order** (Hongwei, 2026-12-30: "First in the room only"): the person's node comes first when the call is on one
confirmed local network, as a desktop's own node does today; otherwise after the listed relays and before contacts'
devices; owned before joined. A relay sends each person's stream to every other one, so a home line would pay about
3.4 Mbit/s of upload for four people outside the house and about 16 for eight. With internet and people in different
places, a listed relay carries most calls; the node carries the room, and a call no listed relay answers. The screens
promise no more than that. "Prefer my node everywhere" may be a later setting. A node is taken only where it can be
dialed (a public address, or the same confirmed local network) and its quote is asked first, as for every hop, so a
node that takes no new sessions is passed over.

**What people will notice** (from pp-cpp-realtime's design, read): "first in the room" means first only where the
call's owner knows everyone is on one confirmed network. Often it doesn't, even in a room; then the node has its turn
after the listed relays, and with no internet those don't answer: how long the pick waits on them first is to be
measured early in the build. A guest whose device has neither a link to the node nor its own record of it can't use a
node that has only private addresses (a device never dials into its local network on a call's say-so): the call moves
to a relay everyone can reach if there is one; with none, that guest alone is refused, with a reason the screen shows,
and the others stay.

**Trusted relays only:** a node the person owns counts as trusted; a node they joined, when its owner is a Friendly
contact and that ownership is proved to the app, not merely stated by the node. The setting governs the relay this
device chooses: the calls the person starts, and a call they take over when its starter leaves. A call they join uses
the relay its owner chose, and the setting's text says so (Hongwei, 2026-12-30: "Say it in the setting").

**The others in the call** didn't choose that node, as they don't choose any call's relay today: the call's details
say it goes "through a relay chosen by" the call's owner, and that a relay sees who is in the call and for how long,
never the content.

**Why:** a group call picks its relay from the seeds, the directory, the DHT and contacts that offer one. A node on
someone's computer is in none of those, so without this M5 carries nothing, a room with no internet has no group call,
and desktops that carried their owner's group calls in the Node role lose that with nothing in its place.
