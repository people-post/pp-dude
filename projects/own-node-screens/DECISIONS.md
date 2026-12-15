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
