# Node on this computer — design

Draft, 2026-12-29; rewritten 2026-12-30 after two rounds with Hongwei (DECISIONS NC012–NC016, which supersede what they
name). pp-node designs its side in a project of its own (node-on-a-computer); this file says what the app needs and
does.

## 1. Who it is for

Two people, one feature (NC002):

| | For a group, for a while | Keep running at home |
|---|---|---|
| Who | A group with a short need: a meeting, a trip, an event, a team for a week | Someone who wants their own node and would not install or operate one |
| How long | Hours to days | Months |
| Members | The group, invited on the spot (link, QR, or a chat card to a contact) | Friends and family, invited over time |
| What matters most | Fast to start, works in one room, leaves nothing behind | Stays up, says plainly how it is |

**In the first version the node runs while the app is open** (NC012): keeping it at home means leaving the app open on
a computer that stays on, and the app's page is the monitor. A node that serves with the app closed is later (§ 11).
Linux, macOS and Windows alike (NC006).

## 2. What runs

The node is **`pp-node-plus` as the app's child process** (NC012): the app starts it when it opens, and it ends when the
app quits, by the app's pipe closing, the same on every system. Running it inside the app's own process was weighed and
not chosen: other people's requests would be parsed beside the person's own keys and messages, a fault in either would
end both, node work would share the call lanes, and the node's services would become a second way of running pp-node
that every change must hold in.

**The app links nothing of pp-node** (NC013). Its five calls into pp-node's hosting library go:
- `ApplyNodeHosting` and `LocalMeshOwnRow` serve the app's Node role, which goes. Of what `ApplyNodeHosting` sets with
  the role off, a client needs `limits` only (pp-cpp-mesh reads it for every role), and the app sets it itself;
  `capacity` and `media_relay_video` are read only by relay servers a client never builds.
- `ConfigureNodeAmpDht` and `ConfigureNodeAmpDirectory` are client setup (DHT tunables, query peers, the directory
  chooser) and move into pp-cpp-mesh, on mesh's own types.

**Helping the network is the person's choice** (NC014). Today a desktop app in the Node role relays and lists itself
without anyone asking. From the release that carries the node it doesn't: helping is the **Help the network** preset
(§ 3), turned on by the person on My node.

**One node per OS user.** The app keeps its own mesh role as Client, and picks free ports for the node (status and Amp)
the first time and keeps them, so another user of the computer gets other ports.

**The app reaches its own node** over Amp on loopback, with the pp-cpp-mesh change of § 10 (not mesh's behaviour
today):
- it registers the node's address as an endpoint of the node's key (`MeshHost::RegisterEndpoint`) and dials that key
  directly; mesh dials loopback only when this device's own app registered it, and drops loopback named by anyone else;
- the node listens on all addresses, never puts loopback in what it advertises and learns no address from the app's
  link; the invite link carries local-network and public addresses only.

**Loopback is transport, not trust.** The claim secret is single-use (CLAIM.md); after the claim every operator call is
signed by the owner's key, as from any other computer. The status token only keeps other users of the computer off the
read-only status route.

## 3. The presets

pp-node's, documented and each run in a lab (NC015, M4); the app picks one and writes its values into the node's
config. Two layers:
- **The owner's**, signed by the owner's app over Amp, live, from any of the owner's devices: invites, the price
  (`offer-set`, friends only), the end notice (`end-set`), and removing a member (the revoke; with `delete_mail` the
  member's mail and files go at once). Who can register is fixed: the owner, people they invite, and members of the
  owner's other relays. Nobody registers without one of these.
- **The node's settings**: the config the app writes, read at start, changed by a quiet restart (§ 8).

| Setting | Friends | Friends, for a while | Help the network (adds to Friends) |
|---|---|---|---|
| Relay, mailbox, store (`node.relay`, `.mailbox`, `.store`) | on | on | on |
| Listed in the directory (`node.listed`) | off | off | on |
| DHT taking part (`capabilities.dht`) | off (it must be, while not listed) | off | on |
| DHT help for others (`node.dht.help`) | off | off | on, the strangers' pool at its defaults |
| Circuit relay (`capabilities.circuit_relay`) | off | off | on, volunteer rules |
| Media relay (`capabilities.media_relay`) | on | on | on |
| Media relay for strangers (`mesh.media_relay_strangers`, M5) | `never` | `never` | `always`, volunteer rate |
| Space for members (`node.store.max_total_bytes`) | 20 GB or a tenth of the free disk, the smaller | the same | the same |
| Per member (`node.store.quota_bytes`) | 256 MiB | 256 MiB | 256 MiB |
| Mailbox (`node.mailbox.max_total_bytes`) | 1 GiB | 1 GiB | 1 GiB |
| Reads per day (`node.store.read_bytes_per_day`) | 4 GiB | 4 GiB | 4 GiB |
| Public files (`node.store.anyone_by`) | nobody | nobody | nobody |
| Grace after a member stops (`node.relay.grace_days`) | 30 days | 0 or 1 day | 30 days |

**Group calls through the node** (M5, NC017): the media relay carries group calls only; a call between two people goes
direct or over a circuit relay, and the Friends presets have the circuit relay off, so two members' call doesn't go
through their node. Members' group calls can find the node because their apps hand calls the nodes they own or are
registered at (§ 10, step 5); where it ranks among relays is NC017's, so the screens promise no more than that order
gives. The media relay serves the devices of the owner and the members whose registrations
hold, from mesh's existing media relay admission, kept current by pp-node as registrations change (within about a
minute, or at once if pp-node pushes it; the screens follow what is built). With strangers `never`, it still serves
the people in a call it already carries. The screens say **"for members and the people in their calls"**, never
"members only", and promise nothing about a device dropped from a member's card before that member's registration
ends. A relay reached only through a public node takes no new sessions (HN007). `mesh.media_relay_strangers` is
`always` when unset, which is today's behaviour for nodes that don't set it. One preset runs at a time.

The process settings are the app's: the data folder in the app's own per-user data folder (never a synced or roaming
one), `PP_NODE_PIN_FILE` (a PIN the app makes, kept outside that folder), `PP_NODE_STATUS_TOKEN`, the status address
`127.0.0.1` on the kept port, and the kept UDP port. "Only this user can read" is the file's mode on Linux and macOS and
its ACL on Windows.

## 4. Starting it

**Me → Nodes → Add a node… → On this computer**, then **For a group, for a while** or **Keep running at home** (and, on
My node, **Help the network**):

1. The app makes the folder, the PIN and the token, writes the preset's config, and starts the child.
2. The node prints its claim code (CLAIM.md's text form) on a machine-readable line of its output (M3); the app claims
   it over Amp with `claim_request` / `claim`, as for any home node (HN005). The person is its owner.
3. My node opens and reads the node's `/status` with the token.

## 5. While it runs

- **Lifetime.** From the app's start to its quit. While the node serves and the computer is on power, the app holds the
  system's request not to sleep. On battery, or on a metered connection, the app stops the child if the owner chose to
  pause (the defaults) and starts it again after. A closed lid still sleeps most laptops, and the page says so.
- **What the system asks.** The node's binary is signed with the app (inside the bundle on macOS). The first time the
  node listens, the firewalls of Windows and macOS ask, and macOS asks for Local Network access; the page says so
  before it happens, and My node says what to change if it was refused.
- **Updates.** A new app starts the node it carries (§ 9), at a quiet moment. A node whose store is newer than the
  binary refuses to start, and My node says "This node was updated by a newer version of the app. Update the app to
  run it."
- **Away.** Silence is the base case: when the app is closed or the computer sleeps, members' apps find out by a failed
  dial and use another way, as for any relay. How soon members find the node after it starts again is pp-cpp-mesh's
  to answer (§ 12).
- **A new address.** A node behind a home router parks on its helpers and its link names them, so members find it after
  the home's address changes. A node reached directly (a public address, or a router mapping) is named in its link by
  its addresses only: when they change, the app sends members the new link as a chat card (it sees its own node's
  addresses in the status). If the app was closed when it happened, members get it when the app next runs.
- **What the owner can see**, said once on the owner's and the members' screens: who is in and since when; members'
  addresses on direct links; when each is online and sends; how much each stores and sends; who is on a call through
  the node and for how long. Not the content: messages, files and calls stay end-to-end encrypted.

## 6. For a group, for a while

- **Joining.** My node shows the group's link as text and a QR code; **Invite a contact…** sends the chat card
  (node-screens ND004).
- **The room.** Members on one network reach the node directly where the firewall lets them. The mesh doesn't find it
  by itself: a member's app registers the invite link's addresses as unproven (pp-cpp-mesh v16.13.0: a failed dial at
  unproven addresses doesn't hold the node down), or finds it by the mesh's local-network announcement, which the apps
  start. A private address on the member's own /24 is dialed first, also with no helper reachable. A group call among
  members takes the node as its relay (NC017), so the room has one with no internet. Which org services a join and a
  group call still touch with no internet is open (§ 12).
- **The end.** The owner ends the group from the app: **End the group** removes its members (the owner's revoke), with
  their mail and files deleted at once or kept for the grace the owner chose (0, 1, 3 or 7 days) for members to
  collect. The app offers it at the time the owner set and reminds them; in this version it doesn't happen by itself
  (§ 11). Members' screens say what the node is set to do, never a promise: they can't check what a node on someone
  else's computer keeps.

## 7. Keep running at home

- **Members** are invited over time as node-screens has it: the price for friends, invites, paid time, the end date.
- **Status** is the node's `/status`, worded for people: "Running", "Friends can reach it", "Friends outside your home
  can't reach it — here's why", "Disk nearly full", "Paused on battery".
- **Removing it.** **Stop and remove** ends the members (as an end date does), stops the child and removes its folder.

## 8. The owner's settings

On My node → **Settings** (NC011), each with its default. A change is written to the config and applied by restarting
the child at a quiet moment (no call relayed through it, nothing mid-upload):

| Setting | Default | Choices |
|---|---|---|
| On battery | Pause | Pause · Keep serving |
| On a metered connection | Pause | Pause · Keep serving |
| Space for members | 20 GB or a tenth of the free disk, the smaller | 5 GB up to half the free disk |
| A group's data after it ends | Kept 1 day, then deleted | Deleted at once · 1 · 3 · 7 days |
| Help the network | Off | Off · On (§ 3) |

## 9. The build and the release

- **The binary is a pp-node release, built by the app's CI** (NC016): `pp-node-plus` from pp-node's source at the
  release tag the app carries, standalone on pp-node's own pins, on each platform, and signed in the app's pipeline.
  pp-node's release workflow needs no new platforms.
- **Which tag.** The app's normal builds carry a pp-node release candidate; an app final release carries a pp-node
  final release and waits for it (NC007).
- **A candidate isn't offered to people** (NC016): no public prerelease page or packages for a candidate; only a final
  release is published. A candidate still builds its images, as today (Hongwei, 2026-12-30). It is a change to
  pp-node's release workflow, his before merge.
- **Tests per platform.** pp-node's suite runs on Linux and macOS, and on Windows for its libraries; with M1 its
  binaries' tests run on Windows too, so the binary the app ships is one its owner tested there.
- **No lib-v pin.** With the app linking nothing of pp-node, nothing in pp-dude needs pp-node's `lib-v*` tags, and
  pp-node stops cutting them; the app pins pp-node's release tag for the binary.
- **DG012.** The app's node proof (`check_node_set.py`, `cmake/PpNodeProofs.txt`, the pin, the standalone build on the
  app's set) goes in the PR that removes the dependency: the app and the node become two released versions on the wire,
  a case of DG012 of their own. In its place, a CI job runs the carried release through exactly the calls the app makes
  (start, claim, operator calls, status, the end with the parent), and the status page shows the version the node
  reports. The job is a `.github` change, Hongwei's before merge; DG012's amendment and the MB008 row are pp-specs's.
- **The labs** build the node and its tools (`pp-node-probe`, `pp-node-load`) from the same release tag, so the app's
  lab tests what ships; a non-required job against pp-node's main warns early. Labs that need a newer mesh than pp-node
  pins run in pp-cpp-mesh's and pp-node's own labs.

## 10. The order of work

1. **pp-cpp-mesh**, a minor: the client DHT and directory setup on mesh's own types. The asker's fields of the DHT
   default-on plan (lookup mode, helpers, helper order, the secret) land in this setup too; their values stay that
   plan's.
2. **pp-cpp-mesh**, two small changes the app's node needs (step 6): one test for loopback and private addresses, then
   an at-once dial for a loopback endpoint this device's own app registered.
3. **pp-dude**: the client path onto step 1, the Node role still on pp-node, behaviour unchanged, with tests pinning it.
4. **pp-node**: M1 Windows binaries (with the ACL checks), M2 the end with the parent, M3 the claim code on the output,
   M4 the preset files and their labs, M5 `mesh.media_relay_strangers`; the release candidate rule.
5. **pp-cpp-realtime and pp-dude**, in the same app release as step 6: a group call learns, as relay candidates of
   their own kind, the nodes the person owns or is registered at; the app feeds them from its own registrations, and
   the ranking, the limits and their order against listed relays stay realtime's (NC017). pp-cpp-realtime's owner
   designs it, and it is read as a lookup and ranking rule before it leaves draft.
6. **pp-dude**: the child-process node, the presets, the screens, the settings; the Node role, the include and the pin
   removed; the DG012 proof replaced by the CI job. **pp-specs**: the MB008 row ("the app links nothing of pp-node")
   and DG012's amendment, in the same batch.

**Upgrading a desktop that runs the Node role today:** it stops serving at the upgrade; its directory row and records
run out by themselves; the new node has its own identity, never the device's. The app says once: "This computer was
helping the network. Turn it on here." The setting is not carried over. With the Node role goes the one case where a
desktop carried its owner's group calls (with a public address, or on one confirmed local network); step 5's
candidates take its place for the person's own node.

## 11. Later

Each needs new code and is not in the first version: the node serving with the app closed (start-up entries, a stop on
its control route, keeping the computer awake itself); a group's end by time (a scheduled revoke, a pp-specs contract);
graces in hours; staying findable on the direct rung after an address change (a kept reservation); a backup and a move
to a new computer; settings changed without a restart. Opening registration to people the owner doesn't know is not
planned: pp-node registers invited people only.

## 12. Open, from other repos

- pp-cpp-mesh: how soon members find the node again after it starts or wakes.
- pp-cpp-mesh and pp-node: which org services a join and a group call touch with no internet.
- pp-cpp-realtime: the design of step 5's candidates (NC017).
- The room with no internet: in pp-cpp-realtime's lab it works when each member's device has a link to the node, and
  the proposed calls design (step 5) also lets a device dial a node on its own list without one; so the node needs no
  local-network announcement of its own. Whether a person in the room whose device has neither is left out of the call
  while the others stay is still being read. If an announcement turns out to be needed after all, it is new pp-node
  code and goes to Hongwei first.
