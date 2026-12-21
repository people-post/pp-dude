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

**On pp-cpp-comms v0.46.0, present's side built** (2026-12-21; the branch pins it, main does not):

- **nd2:** a node invite waiting for us and a payment line with **Pay…** are cards in the 1:1 chat
  (`TranscriptActionCard`, which the group's card became; `present/chat/NodeChatCards`); answered, each is its line
  in pp-cpp-comms' words. **Join**, **Not now** and **Pay…** reach Nodes by the node's key
  (`NodesController::OnChatAction`); a linked device joins nothing. The paid time ending shows its date.
  The owner's page says "Joined" from the invitee's answer. The card's glyph, side and tone wait for the view.
- **nd3:** **Stop the service on a date…**: a pushed page (`node_end`, `NodeEndPage`) offers dates 30, 60 and 90 days
  out, asks once more, and gives the node its end notice; or withdraws the date set. The page waits for the view.
- **Share node link:** a pushed page (`node_share`, `NodeSharePage`): the node's link as text and a QR code, with
  Copy.

No app release carries a comms with node_invite before its membership step is tagged: the invite's stored state
changes format there, the owner's line becomes waiting, joined or ended (no "declined"; **Not now** stays on the
device), and the branch takes that release with pp-node's next library tag (core v7.12.0, amp v9.12.0, mesh v14.6.0).

The view's parts are built: the action card's look, the end page, the share page.

Next: that pin batch (pp-cpp-comms v0.47.0 with its data read of these rows, so the app words them itself), then this
project's PR without nd4 (Hongwei, 2026-12-21). nd4 comes in a later PR once the status call has reached pp-cpp-comms.

Open, carried over from own-node-screens: a restored device lists none of the owner's nodes.
