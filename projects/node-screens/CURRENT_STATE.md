# Node screens — current state

2026-12-21: design proposed; ND001 and ND003–ND007 agreed by Hongwei (ND004: the node invite
as a chat message, no compatibility kept with the control-lane invite); ND002 proposed; ND008's view types agreed
(DESIGN § 5). Under it: own-node-screens on1–on5 (the calls, the claim, the operator key, the message sign).

**nd1 built** (2026-12-21): Me → Nodes, a node's page (ours, a friend's, an invite), Add a node…, Price for friends
and Pay, by key (`src/present/nodes`: the fillers `NodeFill`, `NodesController` and its pages; `src/view/nodes`: the
types and `NodeModels`; the app's `NodesWiring`). Nodes' row on Me counts invites to answer and payments due. A node's
link or claim code scanned or pasted anywhere opens Add a node… (ND002). My relays keeps the https relays and the
delivery choice; the old node blocks there are gone. Not yet: Share node link (pp-cpp-comms' link text, v0.46.0),
the end date (ND007, nd3); the chat cards are nd2.

**nd5, the app's side built** (2026-12-21): Pay's **Open wallet** on computers copies the request, then hands the
`pp-pay-v1:` link to the system; where no wallet took it, it says to paste (a system that cannot tell, Linux's
xdg-open, gets the copy all the same). Waiting: the wallet's registration for the links (pp-ledger-apps) and
PAYMENT.md's line (pp-specs), ND006.

pp-cpp-comms v0.46.0 (node_invite) may be pinned on main for development, but no app release carries a comms with
node_invite before its follow-up Fact service is tagged (the invite's stored state changes format with it).

Next: nd2 with pp-cpp-comms v0.46.0 (the invite and its answers as chat messages, ND004).

Open, carried over from own-node-screens: a restored device lists none of the owner's nodes.
