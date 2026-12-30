# Node on this computer — design

Draft, 2026-12-29. Decisions in [DECISIONS.md](DECISIONS.md); everything here is Proposed unless an entry there says
otherwise.

## 1. Who it is for

Two people, one feature (NC002):

| | For a group, for a while | Keep running at home |
|---|---|---|
| Who | A group with a short need: a meeting, a trip, an event, a team for a week | Someone who wants their own node and would not install or operate one |
| How long | Hours to days | Months |
| Members | The group, invited on the spot (link, QR, or a chat card to a contact) | Friends and family, invited over time |
| Ends | At a time chosen at the start (can be extended) | When the owner stops it |
| What matters most | Fast to start, works in one room, leaves nothing behind | Stays up, survives updates and a new computer, says plainly how it is |

Both run on a computer that stays on: a desktop, or a laptop on power. Linux, macOS and Windows from the first phase
(NC006).

## 2. What runs

The app runs **`pp-node-plus` as a process of its own** beside itself (NC001): the same binary pp-node releases, built
from the pp-node tag the app pins, shipped inside the app's package (NC007). The app starts it, claims it, reads it and
stops it; the node runs whether or not the app's window is open.

Why a process and not the plus services inside the app:

- **It has to outlive the window.** Members' mail waits on it under its terms (registrations, receipts, paid or free
  time). A node that stops when the app quits or restarts for an update is worse than none.
- **Other people's data stays out of the person's process.** The plus services take strangers' input over the network;
  a fault there must not end the person's calls or chats, and the node's keys stay apart from the person's device keys.
- **The layers stay as agreed.** The app links pp-node's hosting library only (pp-specs mesh-node-boundary MB008); a
  service's tier is pp-node's build decision. Linking plus would pin its store, relay and ledger reader into the app.

One node per computer (NC003): while the app's node runs, the app's own mesh role is **Client** on that computer, and
the node does what the app's Node role did (circuit relay, media relay, the directory row, DHT help as pp-node sets
it). The app reaches its own node over loopback first.

## 3. Starting it

**Me → Nodes → Add a node… → On this computer.** One page, two choices:

- **For a group, for a while** — how long: 3 hours, today, 3 days, a week (the longest), and a name for the group's
  node. **Start.**
- **Keep running at home** — **Start**, then the price page node-screens already has (free for friends by default).

Behind **Start**, with no code to copy (NC004):

1. The app writes the node's profile folder in its own data folder (`node/` beside the person's profiles), with
   settings for this use (§ 5, § 6), and starts the binary with a one-time claim secret handed over in a file only this
   user can read.
2. It claims the node at once over loopback with pp-specs CLAIM.md's `claim`, as the owner's app does for a home node
   today (HN005): the person is its owner.
3. It registers the node to start with the user's session (§ 4) and opens **My node**.

The node's identity is its own keys in its own folder, never the person's device keys.

## 4. Keeping it running

| | Linux | macOS | Windows |
|---|---|---|---|
| Starts with the user's session | a `systemd --user` unit | a LaunchAgent | a scheduled task at log-on |
| Starts at boot, before log-on (optional, asks for admin once) | `loginctl enable-linger` | a LaunchDaemon | a scheduled task at start-up |
| Keeps the computer awake while it serves, on power | a logind inhibitor | a power assertion | a power request |
| App quits, updates or crashes | node goes on | node goes on | node goes on |

Per-user first: no admin rights to start, nothing installed for other users. Starting at boot is one switch on My node,
for an always-on desktop that nobody logs on to.

**Laptops.** Keeping awake holds while on power. On battery the node does what the owner chose: **Keep serving** or
**Pause on battery** (default). A closed lid still sleeps on most laptops whatever the node asks; My node says so
plainly ("Closing the lid puts it to sleep: members can't reach it then") rather than promising otherwise. A metered
connection (where the system says so) pauses the big transfers (files, media relay) and keeps the mailbox.

**When it is away** (asleep, paused, off): members' apps see it as offline and use another way they have (their other
relays; a direct link; holding the message to send later). Members learn it is away from the node's own status, not by
guessing (NC010).

**Updates.** The node's binary updates with the app (NC007). The new app replaces the binary and restarts the node at a
quiet moment: no call relayed through it, nothing mid-upload, or within 10 minutes at most. The node's store moves to
a new format by pp-node's own rules; the app never edits the node's files.

## 5. For a group, for a while

- **Joining.** My node shows the group's link as text and a QR code, and **Invite a contact…** sends the chat card
  (node-screens ND004). People in the room scan; people elsewhere get the card. Joining is free (no price for this use).
- **The room.** Members on the same network reach the node directly on its local addresses, without the internet or
  any of the org's services, for messages, files and group calls (it is the group's media relay). Whether today's mesh
  does this with no seed reachable is for pp-cpp-mesh to answer (§ 8).
- **The end.** The end time is the node's end date (node-screens nd3, with hours as well as days). An hour before,
  members see "The group's node stops at 18:00"; the owner can extend it. At the end the node stops taking new
  messages, keeps what members have not fetched for a grace of 24 hours, then deletes the members' data and stops
  (NC009). The owner can turn it into **Keep running at home** instead of ending it.
- **Several at once.** One node per computer: a second group's node is the same node with a second group's invites,
  each invite with its own end.

## 6. Keep running at home

- **Members** are invited over time as node-screens has it today: price for friends, invites, paid time, end date.
- **Status** is node-screens' status call (ND003), read over loopback, worded for people: "Running", "Friends can reach
  it", "Friends outside your home can't reach it — here's why", "Disk nearly full", "Paused on battery".
- **Limits** by default (NC008): invited people only (no strangers registering), a disk quota of 20 GB or a tenth of the
  free disk, whichever is smaller, bandwidth limits as pp-node sets them for a home node. The circuit and media relay
  for others follow the mesh's volunteer rules as today.
- **A new computer.** **Save a node backup…** writes the node's keys and data into one file sealed with a passphrase;
  **Add a node… → On this computer → From a backup** brings it back on the new one, same identity, so members notice
  nothing. Without its keys the node is a new node and every member would have to join again, so the app asks for a
  backup once there are members, and again after big changes.
- **Removing it.** **Stop and remove** tells members (as an end date does), waits out the grace and removes the
  start-up entry and the folder. Uninstalling the app does the same, or asks first where the system lets it.

## 7. Windows

Hongwei, 2026-12-29: Windows with the others; the code should be close (NC006). Where pp-node stands:

- Its capabilities (relay, mailbox, store, the hosting library) already build and test on Windows in its CI.
- Its binaries do not: `PP_NODE_BUILD_APPS` is refused on Windows. The binaries' own code has POSIX parts (the kept
  PIN, reset, the profile lock, file sync in the store's blob files) that need a Windows path.

So the Windows work is pp-node's binaries and a few files under them, not a second design. The app's part (the
scheduled task, the power request, the package) is the same shape as on the others.

## 8. What other repos give

| Repo | What | For |
|---|---|---|
| pp-node | `pp-node-plus` binaries for Windows (x64 first; arm64 after) | NC006 |
| pp-node | a mode for a node an app runs on its own computer: the claim secret handed in a file, loopback admin, settings for each use (§ 5, § 6), keeping awake on power, pausing on battery or a metered connection | NC001, NC004, NC005 |
| pp-node | an end in hours; at the end, a grace, then the members' data deleted | NC009 |
| pp-node | a backup and restore of a node (keys + data, sealed) | § 6 |
| pp-node, pp-cpp-comms | the node's away and back seen by members' apps (in its status or its offer) | NC010 |
| pp-cpp-mesh | members on the same network reach the node with no seed and no internet | § 5 |
| pp-specs | the end in hours and the away state, if they change a contract | NC009, NC010 |

Each named here is the owning repo's to design; this project says what the app needs, not how.

## 9. Open questions (for Hongwei)

1. The group's end: delete members' data after 24 hours, or keep it longer?
2. The longest **for a while**: a week, or more?
3. Strangers: does a node on this computer ever take people who are not invited, or paid hosting? (Today's draft: no.)
4. On battery: pause by default, or keep serving by default?
