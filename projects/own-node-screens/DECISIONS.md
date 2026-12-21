# Own node screens — decisions

Ids `ON…`. Status per entry; a later entry amends or supersedes an earlier one.

## ON001 — Nodes live on My relays

**Status:** Accepted (Hongwei, 2026-12-15). Superseded by [node-screens ND001](../node-screens/DECISIONS.md#nd001--nodes-leave-advanced) (2026-12-21): nodes leave Advanced for Me → Nodes.

A person's node, a friend's node and the invites to nodes are sections of Me → My relays, after the https relays. The
add field and its scan take a node's link as well as an https relay's.

**Why:** to the person a node is where their mail goes, which is what that page answers. One add field for both kinds
means nobody has to know which kind a link is. #957 built the view models for this place.

## ON002 — A plain version first; behaviour below the layout

**Status:** Accepted (Hongwei, 2026-12-15, the first loop's fl1)

The first build shows every feature, reachable and labelled, following the UI design system without polish. All
behaviour is in view models and controllers; the RML and RCSS only place and label. The layouts are arranged afterwards
without rebuilding what is under them.

**Why:** the loop needs the screens soon, and arranging a working page costs less than designing one before the
behaviour exists. Keeping behaviour out of the layout means the arrangement duplicates nothing.

## ON003 — The link's kind picks the call

**Status:** Accepted (Hongwei, 2026-12-15)

Text with a `pp-relay-v1:` link goes to `AddNodeRelay`; anything else goes to the https add as today. A scan from Me
that reads a node's link opens My relays' add with it filled in.

**Why:** the link says what it is; asking the person would add a question they cannot answer.

## ON004 — The sign reads a per-message record, not the node's status

**Status:** Accepted (Hongwei, 2026-12-15)

"Via your node" shows on a message only when that message went through the node: an outgoing copy the node accepted,
or an incoming one read from the node's inbox. The engine keeps which relay carried each message. The node being
reachable is not enough.

**Why:** the loop's point is that the talk goes through the node; a sign that only says the node is up would claim
what it cannot know (with delivery to the first relay, a message can go through the https relay alone).

## ON005 — Add, list and the message sign first; the invite flow is asked first

**Status:** Accepted (Hongwei, 2026-12-15)

The first build is adding a node (by link or scan), the node list with its state, and "Via your node" on messages. The
invite and the join are not built on My relays yet: whether the owner invites from settings or from the friend's chat,
and where the friend sees the invite, is a flow choice for the app's design ([design § 6](DESIGN.md#6-open-the-invite-flow)). It is
answered before either is built. Calls are not in this project (FL009).

**Why:** building the invite in settings and then moving it into the chat would build it twice. Adding a node and its
list belong on My relays whatever the invite does.

*Amended 2026-12-17 (Hongwei):* the invite and the join are built plain on My relays now, for the first loop: Invite…
on a node of ours (the people picker over saved contacts), and the friend's waiting invite with Accept / Decline. As
the fl1 screens (FL007), the behaviour is in the view models and controllers and the markup only places and labels
them, so moving them (into the chat, say) rearranges markup only. #1047 stays open as the brief for that.

## ON006 — Messages through the node; calls as today

**Status:** Withdrawn (2026-12-15): cited instead, see the design's Builds on ([first-loop FL009](https://github.com/people-post/pp-specs/blob/main/programs/first-loop/DECISIONS.md#fl009--in-the-first-loop-messages-go-through-the-node-calls-work-as-today)).

## ON007 — The add field takes a claim code by its kind

**Status:** Accepted (Hongwei, 2026-12-15)

The claim itself is [home-node HN005](https://github.com/people-post/pp-node/blob/main/projects/home-node/DECISIONS.md#hn005--the-owners-app-claims-the-node-and-is-its-operator). For the app: the same add field that takes a link (ON003) takes the node's claim
code, recognised by its kind, and the owner's add is then the claim. Built after the claim's contract is in pp-specs;
until then the add field takes a plain node link.

**Why:** the owner should not need to know whether they hold a link or a claim code; one field takes what the node
shows.

## ON008 — The operator key derives from the recovery seed, in pp-cpp-core

**Status:** Accepted (Hongwei, 2026-12-16); amended by ON009: one key per node

The account's operator key ([CLAIM.md](https://github.com/people-post/pp-specs/blob/main/contracts/relay/CLAIM.md):
made at the first claim, apart from the account key; one may certify all of the account's nodes) is derived from the
account's recovery seed under its own label, beside the account keys' (`account-ml-dsa`, `account-ml-kem`;
[AT_REST_ENCRYPTION § Identity plaintext](../../docs/contracts/AT_REST_ENCRYPTION.md#identity-plaintext-inside-identityenc)).
The derivation lives in pp-cpp-core with the others, with its label and a vector: the label is frozen once a node is
claimed with it, and a shell can derive the same key from the phrase for an owner who lost the app. A later operator key,
if one is ever needed, is a new label, not a counter.

What follows:
- The recovery phrase backs the key up (HN005: the app backs its keys up); a restored or new main device derives the same
  key, so the nodes it certified stay its own.
- Every linked device holds the seed ([M027](../../projects/multi-device-account/DECISIONS.md)), so every linked device
  can derive the key: "only the main device claims" is the app's rule, not the key's.
- An account minted before M023 has no seed. It keeps a random operator key sealed under the profile's DEK in
  `operator_key.enc` (the operator key file's JSON, [OPERATOR_FILES.md § The operator key](https://github.com/people-post/pp-specs/blob/main/contracts/relay/OPERATOR_FILES.md#the-operator-key-secret),
  inside a schema-versioned envelope; [AT_REST_ENCRYPTION § Operator key plaintext](../../docs/contracts/AT_REST_ENCRYPTION.md#operator-key-plaintext-inside-operator_keyenc)),
  and the page tells its owner the key has no backup.
- Until core has the derivation, the app keeps the sealed random key for every account; no app build derives the key
  itself. No build that claims a node has reached anyone yet, so when the derivation lands the app switches to it and the
  sealed file stays only for accounts without a seed.

**Why:** "apart from the account key" means one key per job: its own label, so a signature for one job never serves the
other, and the operator set can change without the account changing. It does not ask for an independent root: both keys
already sit on the device under the same profile key, and whoever holds the phrase holds the account. A copy in the
account locker would add an entry and lean on a provider-held copy for what the phrase already carries.

## ON009 — An operator key per node, derived with its PeerId

**Status:** Accepted (Hongwei, 2026-12-16); amends ON008

A relay id is its founding operator set's hash ([LINK.md](https://github.com/people-post/pp-specs/blob/main/contracts/relay/LINK.md)),
so one operator key for all of an account's nodes gives them all one relay id: tried end to end, a second node took the
claim and held certificate 1 of the first node's relay id, and the app's list (one node relay per relay id) refused it.
So each node gets its own operator key:
- Derived from the recovery seed as ON008's key is, with the node's PeerId in the label: `relay-operator:` followed by
  the PeerId's text form as the claim code carries it. pp-cpp-core fixes the bytes and pp-specs the vectors; core's
  label without a PeerId, never used by a released app, is retired.
- The PeerId is the one the node had when it was claimed, kept with the relay (a later certificate may certify another
  transport key for the same relay id). The app offers no such change, so today it is the link's `peer_id`.
- A restore needs the phrase and the node's PeerId. The node relays themselves are not restored: they live in the
  profile's `our_node_relays.json`, and the account locker keeps only the https relays (pp-cpp-comms
  `RelayAccess::LockerRelays` / `Restore`). The PeerId comes from the account card's `amp_relays` entry when it has
  hints (each ends in `/p2p/<peer_id>`), else from the link the node's status page shows, added again. The derived key
  checks itself: its operator set's hash must be a relay id in the card's `owned_relays`.
- No counter: an index would have to be remembered or guessed, and a reused one would found a relay id that friends'
  apps already hold with another certificate.
- An account without a seed keeps a random key per node, sealed as ON008 says, with no backup.
- CLAIM.md's "one operator key may certify all of an account's nodes" changes to one key per node.

Built in on5 with pp-cpp-core v7.4.0's `DeriveRelayOperatorSeed`.

**Why:** the relay id and the certificate's sequence assume one line of certificates per relay id; two nodes under one
key break both. A relay served by several nodes would be a multi-host relay model that nothing needs.
