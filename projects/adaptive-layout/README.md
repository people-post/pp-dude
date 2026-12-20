# adaptive-layout

One set of views and one navigation model for every window size. The pieces adapt to the width they are given.

- **Top level:** the window chooses one of two entries.
  - Narrow: the tab capsule at the bottom.
  - Wider: the tab rail on the left.
- **Each tab is one stack of pages**, in every layout. The stack's column chooses how it shows:
  - narrow: one page at a time, with back;
  - wide: its first page (the list) stays on the left and the page on top is beside it.
- **A view is one file.** It styles itself by the width of its column, not by the layout's name.

Why it is needed: the screens already look like this model, but the code speaks another one.

- One window switch decides everything.
- Two navigation models:
  - Phones use stacks (#1098).
  - The wide layout uses panes, plus a pushed page over the whole window.
- Eleven views have a `_wide` copy to keep in step.
- Features branch on the layout mode and translate their state by hand when it changes.

Also, a window that narrows jumps straight from list-and-detail to the phone layout. It should first drop the list.

- [DESIGN.md](DESIGN.md): the widths, the stack in a column, the views, what changes for the person.
- [DECISIONS.md](DECISIONS.md): AL001–AL008.
- [PHASES.md](PHASES.md): the order.
- [CURRENT_STATE.md](CURRENT_STATE.md): what is built.

Builds on [nav-stacks](../nav-stacks/), which gave the phones their stacks; this takes them to every layout. Reference:
[docs/ui/WINDOW_SHELL.md](../../docs/ui/WINDOW_SHELL.md).
