# Node screens — current state

2026-12-21: design proposed; ND001 and ND003–ND007 agreed by Hongwei (ND004: the node invite
as a chat message, no compatibility kept with the control-lane invite); ND002 proposed; ND008's view types agreed
(DESIGN § 5). Under it: own-node-screens on1–on5 (the calls, the claim, the operator key, the message sign).

**nd1 built** (2026-12-21): Me → Nodes, a node's page (ours, a friend's, an invite), Add a node…, Price for friends
and Pay, by key (`src/present/nodes`: the fillers `NodeFill`, `NodesController` and its pages; `src/view/nodes`: the
types and `NodeModels`; the app's `NodesWiring`). Nodes' row on Me counts invites to answer and payments due. A node's
link or claim code scanned or pasted anywhere opens Add a node… (ND002). My relays keeps the https relays and the
delivery choice; the old node blocks there are gone.

**nd5, the app's side built** (2026-12-21): Pay's **Open wallet** on computers copies the request, then hands the
`pp-pay-v1:` link to the system; where no wallet took it, it says to paste (a system that cannot tell, Linux's
xdg-open, gets the copy all the same). Waiting: the wallet's registration for the links (pp-ledger-apps) and
PAYMENT.md's line (pp-specs), ND006.

**nd2, nd3 and Share built** (2026-12-21) on pp-cpp-comms v0.47.0 with pp-node lib-v3.14.0, pp-cpp-core v7.12.0,
pp-cpp-amp v9.12.0 and pp-cpp-mesh v14.6.0:

- **nd2:** the node invite and the invitee's pay lines are worded here from pp-cpp-comms' data
  (`ReadNodeRelayLine`; `present/chat/NodeChatCards`), in the person's language: a card while it asks them to act
  (`TranscriptActionCard`, which the group's card became: **Join** / **Not now**, **Pay…** with the amount), else its
  line ("Ann joined your node", "Paid time ends in 3 days", "Tom's node stops on …"). The buttons reach Nodes by the
  node's key (`NodesController::OnChatAction`); a linked device joins nothing. The owner's line is waiting, joined or
  ended; **Not now** stays on the device that said it. The owner's page says "Joined" once the invitee registered at
  the node.
- **nd3:** **Stop the service on a date…** (`node_end`, `NodeEndPage`): dates 30, 60 and 90 days out, asked once
  more, the end notice given to the node; or the date withdrawn.
- **Share node link** (`node_share`, `NodeSharePage`): the node's link as text and a QR code, with Copy.

Next: this project's PR without nd4 (Hongwei, 2026-12-21). nd4 comes in a later PR once the status call has reached
pp-cpp-comms.

Open, carried over from own-node-screens: a restored device lists none of the owner's nodes.
