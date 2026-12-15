# Own node screens — decisions

Ids `ON…`. Status per entry; a later entry amends or supersedes an earlier one.

## ON001 — Nodes live on My relays

**Status:** Proposed (2026-12-15)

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

**Status:** Proposed (2026-12-15)

Text with a `pp-relay-v1:` link goes to `AddNodeRelay`; anything else goes to the https add as today. A scan from Me
that reads a node's link opens My relays' add with it filled in.

**Why:** the link says what it is; asking the person would add a question they cannot answer.

## ON004 — The sign reads a per-message record, not the node's status

**Status:** Proposed (2026-12-15)

"Via your node" shows on a message only when that message went through the node: an outgoing copy the node accepted,
or an incoming one read from the node's inbox. The engine keeps which relay carried each message. The node being
reachable is not enough.

**Why:** the loop's point is that the talk goes through the node; a sign that only says the node is up would claim
what it cannot know (with delivery to the first relay, a message can go through the https relay alone).

## ON005 — Add, list and the message sign first; the invite flow is asked first

**Status:** Proposed (2026-12-15)

The first build is adding a node (by link or scan), the node list with its state, and "Via your node" on messages. The
invite and the join are not built on My relays yet: whether the owner invites from settings or from the friend's chat,
and where the friend sees the invite, is a flow choice for the app's design ([design § 6](DESIGN.md#6-open-the-invite-flow)). It is
answered before either is built. Calls are not in this project (ON006).

**Why:** building the invite in settings and then moving it into the chat would build it twice. Adding a node and its
list belong on My relays whatever the invite does.

## ON006 — Messages through the node; calls as today

**Status:** Accepted (Hongwei, 2026-12-15)

The first loop means messages through the node. Calls keep working as they do; a call through a shared node, and a
sign for it, is a later change of its own (what it needs: design § 3).

**Why:** a call through the node needs the call's hop to pick the shared node, which is work on the call path below
the app; the loop is shown by messages alone.

## ON007 — The owner adds their node by its claim code

**Status:** Accepted (Hongwei, 2026-12-15; pp-node HN005)

The owner's "add my node" is scanning or pasting the claim code the node's first run shows (its link and a one-time
secret). The app makes and keeps the operator key, signs the node's certificate naming the account, and sends
`claim`. Built after the claim's contract is in pp-specs; until then the add field takes a plain node link.

**Why:** a person who is not an expert has no shell to certify the node from; the claim lets the app do it.
