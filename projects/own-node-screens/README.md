# own-node-screens

The screens that let a person use their own node: add it by its link, invite a friend to it and join a friend's, and
see that a message or a call went through it. This is pp-dude's part of the first loop's first phase
(pp-specs [programs/first-loop](https://github.com/people-post/pp-specs/blob/main/programs/first-loop/README.md) § 4,
phase fl1).

- [DESIGN.md](DESIGN.md): the screens, what is under them, what is missing below them.
- [DECISIONS.md](DECISIONS.md): ON001…
- [PHASES.md](PHASES.md): the order.
- [CURRENT_STATE.md](CURRENT_STATE.md): what is built.

The engine is pp-cpp-comms' (`NodeRelaysWorkflow`, `RelayInvites`, the facade's node relay calls) and the node's is
pp-node's ([node-relay](https://github.com/people-post/pp-node/tree/main/projects/node-relay), NR001–NR012).
