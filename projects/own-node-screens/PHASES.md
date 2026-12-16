# Own node screens — phases

Ordering only; status in [CURRENT_STATE.md](CURRENT_STATE.md).

- [x] **on1 Add and list (pp-dude).** The settings commands and the facts mapping for node relays; the add field and
  the Me scan route by link kind; the Your nodes section (state, Remove, delivery).
- [x] **on2 Which relay carried a message (pp-cpp-comms).** The relay that accepted an outgoing copy and the inbox an
  incoming one came from, kept with the message.
- [x] **on3 The message sign (pp-dude).** Pin on2; "Via your node" in a message's status.
- [ ] **on4 The invite and the join.** After the flow is chosen ([design § 6](DESIGN.md#6-open-the-invite-flow)): in settings, the
  picker and the pending section; in the chat, an invite line and its engine notice (pp-cpp-comms) first.
- [x] **on5 The owner's claim.** After pp-cpp-core's claim release ([CLAIM.md](https://github.com/people-post/pp-specs/blob/main/contracts/relay/CLAIM.md)):
  the add field takes a claim code (ON007); the app sends `claim` and keeps the link its reply carries.
- [ ] **on6 The arrangement.** The layouts arranged over the same calls (design § 4).
