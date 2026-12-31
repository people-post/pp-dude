# Node on this computer — phases

Ordering only; status in [CURRENT_STATE.md](CURRENT_STATE.md).

- [ ] **nc0 The design read.** pp-node (2026-12-29), pp-cpp-mesh (the loopback dial and the room, 2026-12-30), Hongwei
  (rounds 1 and 2, 2026-12-30: NC012–NC016). Open: the return from sleep and the org services a join touches
  (pp-cpp-mesh, pp-node).
- [ ] **nc1 pp-cpp-mesh**, a minor: the client DHT and directory setup on mesh's own types, where the DHT default-on
  plan's asker fields (lookup mode, helpers, helper order, the secret) land too; their values stay that plan's.
- [ ] **nc1b pp-cpp-mesh, loopback** (needed by nc4): one test for loopback and private addresses, then an at-once dial
  for a loopback endpoint this device's own app registered.
- [ ] **nc2 pp-dude**: the client path onto nc1, the Node role still on pp-node, behaviour unchanged.
- [ ] **nc3 pp-node** (its project node-on-a-computer): M1 Windows binaries with ACL checks, M2 the end with the
  parent, M3 the claim code on the output, M4 the preset files and their labs, M5 media relay for strangers; the
  candidate rule; a release candidate the app can carry.
- [ ] **nc3b group calls through the person's nodes** (pp-cpp-realtime, then pp-dude; in the same app release as nc4):
  the nodes the person owns or is registered at as relay candidates of their own kind, fed by the app from its own
  registrations (NC017). Built in pp-cpp-realtime (v1.10.0, V071); the app's feed (`LiveMeshNetwork::Deps::list_own_nodes`
  from its node relays, `OwnNodes`) built; the node on this computer joins it with nc4. Only the main device keeps the
  node relays, so the person's nodes carry the calls they start from the device that added the node; their other
  devices come with a later step.
- [ ] **nc4 pp-dude, the node on this computer**, on Linux, macOS and Windows: the CI build and signing at the carried
  tag; Add a node… → On this computer; the presets; the PIN, token and ports; the claim; My node's status and
  settings; keeping awake and pausing; the system's prompts; Stop and remove; End the group; the upgrade notice; the
  Node role, the include, the pin and the DG012 proof removed, and the CI job in their place. With pp-specs: the MB008
  row and DG012's amendment.
- Later (DESIGN § 11): the node serving with the app closed, a group's end by time, graces in hours, staying findable on
  the direct rung, a backup and a move, live settings.
