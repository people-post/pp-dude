# node-screens

Nodes as a place of their own: Me → **Nodes** lists the person's node, the friends' nodes they use and what is owed;
a page per node; one guided page to add a node; invites and payments in the 1:1 chat; one Pay page. It follows
[own-node-screens](../own-node-screens/) (on1–on5 built the calls and a plain layout on My relays); its on6, the
arrangement, is this project.

- [DESIGN.md](DESIGN.md): the screens, what is under each, what other repos still give.
- [DECISIONS.md](DECISIONS.md): ND001…
- [PHASES.md](PHASES.md): the order.
- [CURRENT_STATE.md](CURRENT_STATE.md): what is built.

Behaviour (facts, wording, commands, the engine calls) is `src/present/`; the view types at the seam are agreed before
either side is written ([ND008](DECISIONS.md#nd008--the-seam-is-agreed-before-the-screens)). The engine is
pp-cpp-comms'; the node is pp-node's; the wallet is pp-ledger-apps'.
