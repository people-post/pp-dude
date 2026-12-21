# Node screens — phases

Ordering only; status in [CURRENT_STATE.md](CURRENT_STATE.md). One branch and PR per the project's convention, a
commit per step.

- [x] **nd0 The seam.** The view types agreed and written in DESIGN § 5 (ND008).
- [x] **nd1 The screens on today's data (pp-dude).** Me → Nodes and its badge; Nodes; My node (without Status, end
  date and paid-until per person); a friend's node; Add a node…; the price page; Pay with Copy; the fixes of DESIGN § 4.
  My relays keeps the https relays and the delivery choice.
- [ ] **nd2 The chat cards.** pp-cpp-comms first (ND004: the node invite as a message, the local payment lines); then
  the app pins it, and the group invite, the node invite and the payment rows draw on the one action card
  (pp-cpp-comms v0.46.0: done; pp-dude present: built; the view's card: waiting).
- [ ] **nd3 The end date.** pp-cpp-comms passes `SetEnd` on; the app pins it and adds the page (pp-dude present: built;
  the view's page: waiting).
- [ ] **nd4 The status call.** pp-node, pp-cpp-core, pp-cpp-comms; then My node's Status and People's paid-until.
- [ ] **nd5 The wallet link.** pp-ledger-apps and pp-specs (any time); **Open wallet** on computers (pp-dude: built).
- Later: the wallet in the app (first-loop FL003) replaces the Pay page.
