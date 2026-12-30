# Node on this computer — design

Draft, 2026-12-29; first read by pp-node folded in the same day. Decisions in [DECISIONS.md](DECISIONS.md);
everything here is Proposed unless an entry there says otherwise. pp-node designs its side in a project of its own
(node-on-a-computer); this file says what the app needs and does.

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

The app runs **`pp-node-plus` as a process of its own** beside itself (NC001), shipped inside the app's package
(NC007). The app starts it, claims it, reads it and stops it; the node runs whether or not the app's window is open.

Why a process and not the plus services inside the app:

- **It has to outlive the window.** Members' mail waits on it under its terms (registrations, receipts, paid or free
  time). A node that stops when the app quits or restarts for an update is worse than none.
- **Other people's data stays out of the person's process.** The plus services take strangers' input over the network;
  a fault there must not end the person's calls or chats, and the node's keys stay apart from the person's device keys.
- **The layers stay as agreed.** The app links pp-node's hosting library only (pp-specs mesh-node-boundary MB008); a
  service's tier is pp-node's build decision. Linking plus would pin its store, relay and ledger reader into the app.

**Most of the node's setup is settings pp-node already has.** The app writes the node's config from a preset pp-node
documents for this use: the relay role on with invite-only admission (the owner may open it, § 9), no first-run page,
not listed while invite-only, the store's
`quota_bytes`, `disk_reserve_bytes` and read limits. The values are the app's choice (§ 6). Every setting that decides
what the node does for strangers (DHT help, helpers, the circuit and media relay) is written out, never left to a
default, so a later pp-node release that flips a default changes nothing here until the app chooses to.

**The node in the app's package comes from a pp-node release** (NC007, Hongwei 2026-12-30). The app's normal builds
carry `pp-node-plus` from a pp-node release candidate; an app final release carries a pp-node final release. So:

- **The binary is pp-node's release artifact**, built on pp-node's own pins (DG012: the node as a product), not on the
  app's set. The app's set and its DG012 proof cover only the hosting library the app links.
- **The gates are pp-node's.** Every gate pp-node keeps for its releases is named at that pp-node release, as today:
  store format moves, what the node starts doing for strangers at an upgrade (DHT help and its default among them),
  and the Amp version a node release must carry.
- **An app final release carries a pp-node final release** and waits for it; the app's release notes name it.
- **The library and the binary line up.** Each pp-node release names the lib-v its source equals; the app pins that
  lib-v of the hosting library beside the binary it carries, and the app's build refuses a mismatch (pp-node's
  design, § 8).
- **The app and its node meet only on the wire** (the claim, operator calls, Amp), so they may be on different lower
  pins, and the wire floor holds between them: an app works beside the node release it carries and beside the one
  before it, since an update replaces the app first and the node at a quiet moment.
- **pp-node's releases carry what the app packages**: an artifact per system (Windows among them), and release
  candidates as real tags.

**The app's role on its own computer** (NC003): while the node runs, the app is a Client, and the node does what the
app's Node role did (circuit relay, media relay where it is reachable, the directory row, DHT help as the app's
settings for it say). It stays a Client while the node is paused or asleep: the owner chose to pause what this
computer serves, and the app doesn't serve it in the node's place.

**The app reaches its own node** over Amp on the loopback address. Per pp-cpp-mesh:
- **How the app dials:** it registers the node's full address as an endpoint of the node's key
  (`MeshHost::RegisterEndpoint`, proved: the app started that node) and dials or opens on that key. It doesn't go
  through the mesh's reach, which treats loopback as a non-public address and waits for a seed first. That stays so
  until pp-cpp-mesh changes the rule. A loopback address given as a seed or a directory row is dropped.
- **Admission:** the node admits the app from loopback like any client; such a link is not taken as evidence of reach.
- **Keeping loopback out of what the node publishes:**
  - the node listens on all addresses (`0.0.0.0` or `::`), never on `127.0.0.1` alone;
  - loopback is never in its advertised or DHT listen addresses, which go out unchecked;
  - the node learns no address of its own from the app's link;
  - the invite link and the share page carry the node's local-network and public addresses only, never loopback. The
    mesh dials a loopback address only when this device's own app registered it, and drops loopback named by anyone
    else (an invite, a card, a DHT record, a peer).

**Each OS user runs their own.** Per-user, with no admin rights, means each user of a computer can start a node. The
app picks free ports for its node (status and Amp) the first time and keeps them, so a second user's node simply gets
other ports; neither sees the other's files. Members on the local network reach each node on its own port.

## 3. Starting it

**Me → Nodes → Add a node… → On this computer.** One page, two choices:

- **For a group, for a while** — how long: 3 hours, today, 3 days, a week (the longest), and a name for the group.
  **Start.**
- **Keep running at home** — **Start**, then the price page node-screens already has (free for friends by default).

Behind **Start**, with nothing to copy or scan (NC004):

1. The app makes the node's folder in its own per-user data folder (`node/` beside the person's profiles), writes its
   config (§ 2) and makes its PIN, kept in a file the node reads (`PP_NODE_PIN_FILE`), so the node's vault opens on
   every restart unattended (HN004). The status token (`PP_NODE_STATUS_TOKEN`) is made and kept the same way: loopback
   is open to other users of the computer, so the token is required.
2. It starts the binary. The node writes its claim code (the same text its QR code holds) into a file in that folder.
3. The app reads the claim code from the file, as it would from a scan, and claims the node over Amp with pp-specs
   CLAIM.md's `claim_request` / `claim`: the person is its owner. The claim secret is the node's, in its memory, for
   30 minutes, as for any home node.
4. It registers the node to start with the user's session (§ 4) and opens **My node**.

"Only this user can read" is the file's mode on Linux and macOS, and its ACL on Windows (the per-user LocalAppData
folder gives owner-only rights). The node's identity is its own keys in its own folder, never the person's device
keys.

**Where they live** (pp-node's proposal):
- **The node's folder** (identity, vault, relay seeds, data) is per user and never synced:
  - Linux: `$XDG_DATA_HOME/<app>/node/` (folder 0700, files 0600);
  - macOS: `~/Library/Application Support/<app>/node/`, the same modes;
  - Windows: `%LOCALAPPDATA%\<app>\node\`, never Roaming, which would copy the keys to another machine. The node sets
    a protected DACL (the user and SYSTEM only) and checks it at start, as the modes are checked elsewhere.
- **The kept PIN** lives outside that folder, so a copy of the folder alone doesn't open the vault (HN004), with the
  status token beside it:
  - Linux: `$XDG_STATE_HOME/<app>/node-pin` (0600);
  - macOS: a separate 0600 file first, a Keychain item later;
  - Windows: a file sealed for the user with DPAPI, useless under another user or on another machine.
- **The system's own backups** (Time Machine, a home-folder backup) copy the node's folder. A computer restored from
  one holds a second copy of the identity; the move rule of § 6 handles it as an old copy coming back.

**Loopback is transport, not trust.** Being on the same computer grants nothing. The claim secret is single-use: it
dies with the first claim or a restart (CLAIM.md). After the claim, every operator call the app makes is signed by the
owner's key, as from any other computer. The status token only guards the read-only status route against other local
users.

## 4. Keeping it running

| | Linux | macOS | Windows |
|---|---|---|---|
| Starts with the user's session | a `systemd --user` unit | a LaunchAgent | a scheduled task at log-on |
| Starts at boot, before log-on (optional, asks for admin once) | `loginctl enable-linger` | a LaunchDaemon | a scheduled task at start-up |
| Keeps the computer awake while it serves, on power (held by the node itself) | a logind inhibitor | a power assertion | a power request |
| App quits, updates or crashes | node goes on | node goes on | node goes on |

Per-user first: no admin rights to start, nothing installed for other users. Starting at boot is one switch on My node,
for an always-on desktop that nobody logs on to.

**What the system asks** is the app's to handle, and the person is told before it happens. The node's binary is
signed and notarized with the app, inside the app's bundle on macOS. The first time the node listens, Windows
Firewall and the macOS firewall (where it is on) ask whether it may take connections, and macOS asks for Local Network
access. Before **Start** shows that question, the page says: "Your computer will ask whether the node may accept
connections. Allow it, or people on your network can't reach it." If it was refused, My node says so and how to
change it. On Windows the installer may add the rule instead (admin once).

**Laptops.** The node holds the keep-awake itself, so it holds with the app closed, while on power. On battery the
node does what the owner chose: **Keep serving** or **Pause on battery** (default); the node reads the power source
itself. A closed lid still sleeps on most laptops whatever the node asks; My node says so plainly ("Closing the lid
puts it to sleep: members can't reach it then") rather than promising otherwise. A metered connection pauses the big
transfers (files, media relay) and keeps the mailbox; the app tells the node while it runs, and with the app closed
the node keeps the last state it was told (§ 9).

**When it is away** (NC010). Silence is the base case: a lid closes and nothing is sent. Members' apps do the right
thing on plain silence, as for any relay (their other relays, a direct link, holding the message to send later),
finding it by a failed dial (today a coded failure after about 14 s). A planned absence (a pause, a stop, a sleep the
system gives notice of) may also be told, which only makes members' apps turn sooner: a hint, never something they
rely on. If that hint goes into an offer or a status other apps read, it is a contract change and goes through
pp-specs.

**Coming back** matters as much. After a sleep, members' reach records may hold the node down for minutes (5 minutes,
doubling). A node back from sleep must be found again by its members within a stated time; it reaches out on wake
(pp-cpp-mesh, § 8).

**Updates.** The node's binary updates with the app (NC007). The new app stops the node at a quiet moment (no call
relayed through it, nothing mid-upload, or within 10 minutes at most), replaces the binary, and starts it again. It
stops it with a stop verb on the node's loopback control route, on every system: Windows has no SIGTERM, and a
running binary can't be replaced there. The node's store moves to a new format by pp-node's rules; the app never
edits the node's files. An app rolled back to an older version meets a store in a newer format: the node refuses to
start, plainly, and My node says "This node was updated by a newer version of the app. Update the app to run it."

## 5. For a group, for a while

- **Joining.** My node shows the group's link as text and a QR code, and **Invite a contact…** sends the chat card
  (node-screens ND004). People in the room scan; people elsewhere get the card. Joining is free (no price for this use).
- **The room.** Members on the same network reach the node directly on its local addresses, for messages, files and
  group calls, where the firewall lets them (§ 4).
  - **Finding the node:** the mesh does no discovery of its own, so members' apps supply the node's local address.
    They take it from the invite link, or from the mesh's local-network announcement (`LanMdnsDiscovery`), which the
    node's app and members' apps start. A node that also has a public address keeps its local ones out of its
    published row and record, so the directory never gives them.
  - **Unproven addresses:** a member's app registers the addresses an invite link carries as unproven (another
    device's word). Since pp-cpp-mesh v16.13.0, a failed dial at unproven addresses counts for nothing in the reach
    record, so a stale invite address can't hold the node down. A completed dial proves the address.
  - **With no helper reachable:** a private address on the member's own /24 is dialed first. Off it, the seed park
    fails at once and the direct dial goes ahead (pp-cpp-mesh). The node is the group's media relay where members reach it directly; a node that is only reachable
  through a relay offers none (HN007), so a laptop behind a home router serves members outside the room without one.
  The invite link already carries the node's addresses, and a free join needs no payment check; which org services a
  join and a group call still touch today (seeds, the directory, anything else) is the question for pp-cpp-mesh and
  pp-node, and the answer may be "none" or a short list.
- **The end is the group's, not the node's** (NC009). At the group's end time the node revokes the group's members, a
  revoke scheduled when the group starts (pp-node's proposal). A revoked member takes nothing new and collects what
  waits for them for the grace; after the grace the node deletes that member's data in every service (mailbox, files,
  relay records, the registration). A registration's own end can't do this: a member's renewal, or a new registration
  without an invite, gives another 90 days whatever the invite's end.
  - **Where the schedule lives:** the node keeps "these accounts end at T" from a signed owner call over Amp, the
    owner's revoke with a time. A revoke changes who is a member, so it is the owner's signed act, not a local edit,
    and the same call works from the owner's phone and for a home node. It is a pp-specs contract (§ 8). The schedule
    survives a restart and a sleep: a revoke whose time passed while the computer slept is carried out at wake, before
    the node serves anyone. Extending is a new signed call that replaces the time. Other groups and home members on the same node
  go on. An hour before, members see "The group's node stops at 18:00"; the owner can extend it, or turn the group's
  members into home members instead.
- **A node that only ever served this group** also ends as a node: the owner's end notice (node-screens nd3) at the
  same time, and when the last grace is over it stops and says "Ended". **Stop and remove** does the same at once.
- **Hours.** Today's ends, graces and end notices are counted in days; this use needs hours, so pp-node counts them in
  seconds (§ 8).

**What members are told about their data.** Members can't check what a node on someone else's computer keeps, and
nothing can force it. The owner's screens may say "the node deletes members' data at the end". Members' screens say
"set to delete at the end", never "deleted" as a promise.

**What the node's owner can see**, said once on the owner's and the members' screens alike: who is in the group and
since when; members' network addresses when they connect directly; when each member is online and sends; how much
each member stores and sends; and where a group call goes through the node, who is on it and for how long. Not the
content: messages, files and what is said stay end-to-end encrypted. The screens claim no more privacy than that.

## 6. Keep running at home

- **Members** are invited over time as node-screens has it today: price for friends, invites, paid time, end date.
- **Status** is node-screens' status call (ND003), worded for people: "Running", "Friends can reach it", "Friends
  outside your home can't reach it — here's why", "Disk nearly full", "Paused on battery".
- **Limits** by default (NC008): invited people only (no strangers registering; the owner may open it, § 9); a disk
  quota of 20 GB or a tenth of
  the free disk, whichever is smaller, as the store's `quota_bytes` with a `disk_reserve_bytes` kept free; the store's
  read limits per day as pp-node's preset has them. The circuit and media relay for others follow the mesh's volunteer
  rules as today.
- **A new computer.** **Save a node backup…** writes a file in pp-node's backup format, sealed with a passphrase of its
  own (not the PIN); the app only moves the file. The keys (identity, the relay's signing seed, the certificate,
  members' registrations: small) are always in it; members' data (mail and files: up to gigabytes) is a choice.
  **Add a node… → On this computer → From a backup** brings it back on the new computer, same identity, so members
  notice nothing (without the data, mail and files not yet fetched are lost). The app asks for a key backup once there
  are members.
- **A restore is a move.** Two nodes with one identity is a fault for every member, so the old one must end or refuse
  to run. A restore can't stop an old copy that is offline, so the move is recorded, and enforced when the two meet
  (pp-node's proposal):
  - A backup carries the node's generation. The restored node starts at the next one, and the owner's app (its
    operator) certifies it again with a newer certificate.
  - When the owner's app reaches the old copy, it sends a "moved" signed by the operator key. The old copy stops as
    moved, refuses to start again, and keeps its files until the owner removes them.
  - An old copy that comes back unseen meets members and relays that follow the newest certificate for the node. It
    learns of the newer one from the first answer that names it, and stops as moved. Until then, at worst it holds mail
    no member fetches.
  - The restore page says it once: "Your old computer's node stops when it's next online. Don't run both."
  - If the certificate's freshness or the "moved" statement changes a relay contract (CLAIM.md, the certificate), it
    goes through pp-specs.
- **Removing it.** **Stop and remove** tells members (as an end date does), waits out the grace, deletes the members'
  data, and removes the start-up entry and the folder. Uninstalling the app does the same, or asks first where the
  system lets it.

## 7. Windows

Hongwei, 2026-12-29: Windows with the others; the code should be close (NC006). Where pp-node stands:

- Its capabilities (relay, mailbox, store, the hosting library) already build and test on Windows in its CI.
- Its binaries do not: `PP_NODE_BUILD_APPS` is refused on Windows. Their own code needs a Windows path for the kept
  PIN, reset, the profile lock, file sync in the store's blob files, the stop (no signals there: the loopback stop
  verb, § 4), and the checks that a secret file is the user's alone (ACLs, not modes: today's mode checks do nothing
  on Windows).

So the Windows work is pp-node's binaries and a few files under them, not a second design. The app's part (the
scheduled task, the firewall rule, the package) is the same shape as on the others.

## 8. What other repos give

| Repo | What | For |
|---|---|---|
| pp-node | `pp-node-plus` binaries for Windows (x64 first; arm64 after), with the stop verb and ACL checks | NC006, § 4 |
| pp-node | a documented preset for a node an app runs; the claim code written to a file; pause, resume and stop on the loopback control route | NC004, § 2, § 4 |
| pp-node | admission open to anyone, as a setting beside invite-only, each value of § 9's table stated in the preset; per-person limits for registrations without an invite; when closed, a renewal without an invite refused | NC008 |
| pp-node | keep-awake held by the node; power source read by the node; metered as told | NC005 |
| pp-node | ends, graces and notices in seconds; a group's end as a scheduled revoke of its members, moved by extending; after the grace, the member's data deleted in every service; a node-wide end that stops and says "Ended" | NC009 |
| pp-specs | the owner's revoke with a time (drafted by pp-node): kept across restarts and sleep, carried out at wake before serving; extending as a new signed call that replaces the time; what members are told and when | NC009 |
| pp-node | a versioned backup format (keys always, data optional), sealed with a passphrase; proposed: a restore that is a move (a generation, a newer certificate, a signed "moved") | § 6 |
| pp-node | proposed: the node's folder per user and never synced, the kept PIN outside it (DPAPI on Windows) | § 3 |
| pp-node | a planned absence told (a hint) | NC010 |
| pp-node | release candidates the app's normal builds can carry, a final release for an app final release; how the lib-v pin and the release line up; the update notice saying "update the app" | NC007 |
| pp-cpp-comms, pp-cpp-realtime | members' apps turn sooner when a node says it is away; plain silence handled as today | NC010 |
| pp-cpp-mesh | a node back from sleep found again by its members within a stated time | § 4 |
| pp-cpp-mesh, pp-node | which org services a join and a group call touch today | § 5 |
| pp-cpp-mesh | answered 2026-12-30: the loopback dial (register and dial, not reach), admission, what keeps loopback unpublished; members on a LAN with no helper (the app supplies the address; unproven invite addresses, v16.13.0) | § 2, § 5 |
| pp-cpp-mesh | agreed: loopback is dialed only when this device's own app registered it, dropped when anyone else names it; proposed: all of 127/8 and IPv4-mapped loopback filtered as loopback | § 2 |
| pp-specs | the end in seconds and the away state, if they change a contract | NC009, NC010 |
| pp-dude | the start-up entries, the firewall rule, signing and notarizing, Local Network access, uninstall | § 3, § 4 |

Each named here is the owning repo's to design; this project says what the app needs.

## 9. Decided, and what the owner can change

Hongwei, 2026-12-30: "I agree with the defaults, but I'd like to some of them, especially key knobs for user so they
can still have chance to change. For release dependency, I think we can do normal builds based on pp-nodes release
candidates only mandate final release to take node official release."

**Decided:**

1. Who can join: invited people only by default; the owner may also let in people they don't know (NC008, NC011;
   Hongwei, 2026-12-30: "I'd like to put invite people only or allow strangers also something user can change in settings, with default to invite people only.").
2. The node's version: normal builds carry a pp-node release candidate; an app final release carries a pp-node final
   release (NC007, § 2).
3. A group's end is per group (its members are revoked at the end; other groups go on), not per node (NC009).

**Defaults the owner can change** (NC011), on My node → **Settings**, each with its default:

| Setting | Default | Choices |
|---|---|---|
| On battery | Pause | Pause · Keep serving |
| On a metered connection | Pause files and calls, keep messages | Pause files and calls · Keep everything going |
| Space for members | 20 GB or a tenth of the free disk, whichever is smaller | 5 GB up to half the free disk |
| A group's data after it ends | Kept 24 hours, then deleted | 1 hour · 24 hours · 3 days · 7 days |
| How long a group's node runs | Chosen at the start: 3 hours, today, 3 days, a week | Extend at any time, as often as wanted |
| A node backup | Keys only | Keys and members' data, chosen each time |
| Start before anyone logs on | Off | On (asks for admin once) |
| Who can join (keep running at home only) | Invited people only | Invited people only · Anyone who finds it |

The metered setting is followed while the app runs; with the app closed the node keeps the last state it was told.

How a change takes effect (pp-node):
- **On battery** is read by the node itself, and **metered** is told by the app while it runs.
- **Extending a group** moves the scheduled revoke of its members at once, by a signed owner call. It can't wait, since an
  extension made minutes before the end must land first.
- **Space for members**, **how long a group's data is kept** and **who can join** go into the node's config, applied by
  a restart at a quiet moment, as an update is (who can join: pp-node to confirm).
- **What a backup holds** is chosen at backup time, and **starting before log-on** is the app's own start-up entry.

**Letting in people you don't know** is for **Keep running at home** only. A group's node, which ends in hours or
days, takes no registrations without the group's link, and the setting isn't shown for it.

Turning it on says once, before it takes effect, what the owner gives up:

> Anyone will be able to find this computer's network address. People you don't know will connect to it and keep
> messages and files on its disk, up to the space you set. Their content is encrypted: you can't see it. You can
> remove anyone, and turn this off at any time.

What opening turns on, each as its own stated value in the node's config (never "listed and what follows"):

| | Invited people only | Anyone who finds it |
|---|---|---|
| The node's directory row | not listed | listed |
| Registrations without an invite | refused | taken, free, within the node's free pool |
| The node's record in the DHT | not published | published |
| Walking the DHT for others | off | off |
| The circuit relay and media relay for strangers | the mesh's volunteer rules | the same, unchanged |

The space for members and the read limits hold per person as for invited members, so no one stranger can fill the
disk. Charging strangers is not in the first version: the page says "Free" and nothing else, and paid hosting is a
later step that comes back to Hongwei (it would need the owner's payment settings first, as charging friends does).

Turning it off: the directory row and the DHT record go at once, no one new registers without an invite, and people
already in stay until their registration ends; a renewal without an invite is then refused (pp-node, § 8).

What stays fixed: a group's end per group; what the node does for strangers on the network (relaying, DHT help:
written out by the app, § 2).
