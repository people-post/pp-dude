# Node on this computer — current state

2026-12-29: design drafted. The brief (two uses, an always-on desktop or laptop) and Windows with the others (NC006)
are Hongwei's. pp-node read it the same day; its corrections were folded in.

2026-12-30: pp-cpp-mesh answered the loopback dial and members on a LAN with no helper (DESIGN § 2, § 6). Hongwei
agreed the defaults and the owner's settings (NC011), and the release dependency (NC007). He then said he doesn't want
new pp-node features unless they're needed: "strangers" meant existing services with free tiers, like DHT. Two rounds
followed:
- Round 1: the node is the app's child process and lives with the app (NC012); the app links nothing of pp-node
  (NC013); helping the network is the person's choice (NC014).
- Round 2: three presets and the five pp-node items M1–M5, the rest later (NC015); the app's CI builds the node from
  source at the carried tag, `lib-v*` tags stop, and a candidate isn't offered to people (NC016).

The candidate rule: no public prerelease or packages, and a candidate's tag still builds its images (Hongwei). The
design is rewritten to these. Nothing built. Open:
pp-cpp-mesh on the return from sleep; pp-cpp-mesh and pp-node on the org services a join touches with no internet.
Then the review found that a group call never picks a node it isn't told of: Hongwei added NC017 (group calls through
the nodes the person owns or is registered at, designed by pp-cpp-realtime's owner, in the same app release as the
node). Next: nc1 (pp-cpp-mesh's client setup).
