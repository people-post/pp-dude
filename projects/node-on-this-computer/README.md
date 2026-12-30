# node-on-this-computer

A person turns the computer the app runs on into their node: `pp-node-plus`, run by the app as its child while the
app is open, owned by them from the first minute, with no second install and no shell. Two uses, one node:

- **For a group, for a while** — a group that needs a working network for hours or days sets one up in a few taps and
  the owner ends it from the app.
- **Keep running at home** — a person who would not run a separate node keeps one on an always-on computer, for
  months.

The computer is a desktop or a laptop that stays on, on Linux, macOS and Windows alike.

- [DESIGN.md](DESIGN.md): what runs, how it starts and ends, what the person sees, what other repos give.
- [DECISIONS.md](DECISIONS.md): NC001…
- [PHASES.md](PHASES.md): the order.
- [CURRENT_STATE.md](CURRENT_STATE.md): what is built.

It builds on [node-screens](../node-screens/) (Me → Nodes, My node, the status call, the end date) and on pp-node's
[home-node](https://github.com/people-post/pp-node/tree/main/projects/home-node) (the claim, the first-run rules, the
reach answers). The node is pp-node's; the screens and the running of it are the app's.
