# Own node screens — phases

Ordering only; status in [CURRENT_STATE.md](CURRENT_STATE.md).

- [x] **on1 Add and list (pp-dude).** The settings commands and the facts mapping for node relays; the add field and
  the Me scan route by link kind; the Your nodes section (state, Remove, delivery).
- [x] **on2 Which relay carried a message (pp-cpp-comms).** The relay that accepted an outgoing copy and the inbox an
  incoming one came from, kept with the message.
- [x] **on3 The message sign (pp-dude).** Pin on2; "Via your node" in a message's status.
- [x] **on4 The invite and the join (plain).** Built plain on My relays (ON005 as amended 2026-12-17): Invite… on a node
  of ours through the people picker, the waiting invites with Accept / Decline. Where they end up (the chat, say) is
  #1047's rearrangement; an invite line in the chat and its engine notice (pp-cpp-comms) come with it.
- [x] **on5 The owner's claim.** After pp-cpp-core's claim release ([CLAIM.md](https://github.com/people-post/pp-specs/blob/main/contracts/relay/CLAIM.md)):
  the add field takes a claim code (ON007); the app sends `claim` and keeps the link its reply carries.
- [ ] **on6 The arrangement.** The layouts arranged over the same calls (design § 4).
