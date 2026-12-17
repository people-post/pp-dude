# nav-stacks

Phone navigation as iOS has it: each tab is one stack of pages, and each stack has one bar on top of its pages. A page
does not draw a bar; it says what the bar shows (its title, its buttons, the chat's own centre) and the bar changes as
pages come and go. The back chevron stays where it is, so what a finger presses there stays on the screen.

Today three mechanisms push on phones (the chat overlay, the pushed-page stack, settings' own back) and each page draws
its own bar, so a back or menu button rides away with its page, about twenty views copy the same bar, and the squeeze
of the page under a push has three cases. The wide layout (panes) is not changed.

- [DESIGN.md](DESIGN.md): the stack, the bar, what each page moves to, what changes for the person.
- [DECISIONS.md](DECISIONS.md): NV001…
- [PHASES.md](PHASES.md): the order.
- [CURRENT_STATE.md](CURRENT_STATE.md): what is built.

Starts from pp-dude #1090 (pages instead of stacked sheets, one slide, the squeeze) and #1097 (a round button's press
is seen before it acts). Reference: [docs/ui/WINDOW_SHELL.md](../../docs/ui/WINDOW_SHELL.md).
