# Node screens — current state

2026-12-21: design proposed; ND001 and ND003–ND007 agreed by Hongwei (ND004: the node invite
as a chat message, no compatibility kept with the control-lane invite); ND002 proposed; ND008's view types agreed
(DESIGN § 5). Under it: own-node-screens on1–on5 (the calls, the claim, the operator key, the message sign).

**nd1 built** (2026-12-21): Me → Nodes, a node's page (ours, a friend's, an invite), Add a node…, Price for friends
and Pay, by key (`src/present/nodes`: the fillers `NodeFill`, `NodesController` and its pages; `src/view/nodes`: the
types and `NodeModels`; the app's `NodesWiring`). Nodes' row on Me counts invites to answer and payments due. A node's
link or claim code scanned or pasted anywhere opens Add a node… (ND002). My relays keeps the https relays and the
delivery choice; the old node blocks there are gone. Not yet: Share node link (pp-cpp-comms' link text, v0.46.0),
the end date (ND007, nd3), the wallet link (nd5); the chat cards are nd2.

Next: nd2 with pp-cpp-comms v0.46.0 (the invite and its answers as chat messages, ND004).

Open, carried over from own-node-screens: a restored device lists none of the owner's nodes.
