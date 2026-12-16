# Own node screens — decisions

Ids `ON…`. Status per entry; a later entry amends or supersedes an earlier one.

## ON001 — Nodes live on My relays

**Status:** Accepted (Hongwei, 2026-12-15)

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

## ON006 — Messages through the node; calls as today

**Status:** Withdrawn (2026-12-15): cited instead, see the design's Builds on ([first-loop FL009](https://github.com/people-post/pp-specs/blob/main/programs/first-loop/DECISIONS.md#fl009--in-the-first-loop-messages-go-through-the-node-calls-work-as-today)).

## ON007 — The add field takes a claim code by its kind

**Status:** Accepted (Hongwei, 2026-12-15)

The claim itself is [home-node HN005](https://github.com/people-post/pp-node/blob/main/projects/home-node/DECISIONS.md#hn005--the-owners-app-claims-the-node-and-is-its-operator). For the app: the same add field that takes a link (ON003) takes the node's claim
code, recognised by its kind, and the owner's add is then the claim. Built after the claim's contract is in pp-specs;
until then the add field takes a plain node link.

**Why:** the owner should not need to know whether they hold a link or a claim code; one field takes what the node
shows.
