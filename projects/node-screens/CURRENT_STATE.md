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

nd1, nd2, nd3, Share and nd5's app side reached main with #1136 (2026-12-22).

**nd4 built** (2026-12-22) on pp-cpp-comms v0.49.0 (`NodeRelayOwnerStatus`, `NodeRelayOwnerMembers`): our node's page
reads its status and members each time it opens (`NodesCommands::owner_read`, `NodeOwnerFacts`), on a worker. The
Status block says the version and whether an update is due, how long it has been up, how it is reached and why not, when
it stops, how many accounts it holds and its storage (`NodeStatusLines`). A node before pp-node lib-v3.16.0 answers
`relay_upgrade_required`: the block says "Update your node to see its status." People show until when each is in ("Paid
until …" on a priced node), "Access removed" for a revoked one, and add who joined by the node's link. A friend's node
is never asked.

**ND009 built** (2026-12-31) on pp-cpp-comms v0.106.1: **Add a node…** asks **Is this your own node?** before a claim
code is claimed (nothing reaches the node before the answer) and when the add of a link says the node names this account
(`relay_owner_word_needed`) or the link's node is listed as ours and was never answered for; the yes goes with the add,
or to the node listed (`ConfirmOwner`). A node of ours kept before this was asked shows the question above its owner's
tools on its page (`NodePageShown::ask_owner`) until answered; **No** there removes it after a confirm. Calls'
`OwnNodes` count a node of ours only once it was answered for, and a friend's node's owner only when owned both ways
(`NodeRelayAccess::OwnedBothWays`). Only the main device asks: a device that was the main one keeps its list, and a node
not answered for there counts for nothing until it is added again on the new main device.

Next: nd4's PR. nd5's other side waits on pp-ledger-apps and pp-specs.

Open, carried over from own-node-screens: a restored device lists none of the owner's nodes.
