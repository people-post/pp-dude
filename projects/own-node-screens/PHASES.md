# Own node screens — phases

Ordering only; status in [CURRENT_STATE.md](CURRENT_STATE.md).

- [ ] **on1 Add, list, invite, join (pp-dude).** The settings commands and the facts mapping; the add field and the Me
  scan route by link kind; the Your nodes and Invites to nodes sections; the invite picker. Until pp-cpp-comms has the
  eligible-contacts query, the picker lists contacts and the engine's refusal is worded; until it has the invite hook,
  the count follows the our-relays change.
- [ ] **on2 Engine for the sign and the picker (pp-cpp-comms).** Which relay carried each message, kept with it; the
  eligible-contacts query; the invite-arrived hook.
- [ ] **on3 The message sign, the exact picker (pp-dude).** Pin on2; "Via your node" in a message's status; the picker
  from the query; the count from the hook.
- [ ] **on4 The call sign (pp-cpp-comms, pp-cpp-mesh, pp-dude).** The call's hop through the shared node and its
  identity in the call's state; "Through your node" in the call's status line.
- [ ] **on5 The arrangement.** The layouts arranged over the same calls (§ 4 of the design).
