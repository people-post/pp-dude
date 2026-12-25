# Adaptive layout — decisions

Ids `AL…`. Status per entry; a later entry amends or supersedes an earlier one.

## AL001 — The window picks capsule or rail at 600dp

**Status:** Accepted (Hongwei, 2026-12-18)

- **Under 600dp:** the window is the phone layout, with the tab capsule at the bottom.
- **From 600dp:** the window has the tab rail on the left.

The width is the only input: there is no device rule. The tablet's own 900dp breakpoint goes, and so does
`ShellLayout::ForDevice`. The switch keeps an 8dp hysteresis, so a width on the edge does not flap.

**Why:** phones are portrait only on both platforms (packaging/ios/Info.plist, AndroidManifest.xml), so they are
320–440dp wide and always get the capsule. Tablets in portrait are 744dp (iPad mini) and wider, so they always get the
rail, with no Split View needed. 600dp is also Android's own line between phone and tablet layouts. The tablet rule
only existed because one switch had to decide the columns too (AL003 now does that).

## AL002 — Every layout is per-tab stacks

**Status:** Accepted (Hongwei, 2026-12-18)

The stacks phones have (NV001, NV002) are the navigation model in every layout. A tab keeps its stack in the rail
layout as on phones. Leaving a tab and coming back shows its pages, and a window crossing a width keeps every tab's
stack.

These go:
- the panes chosen by features (`set_primary_pane`);
- the wide layout's one-level pushed layer with its own back;
- the clearing of a tab on a switch (`ClearTabContext`);
- the conversion between the two models on a mode change (`ShellHost::OnLayoutModeChanged`, and the controllers'
  `SyncLayoutMode`).

**Why:** one model is one set of rules to get right. The person finds a tab as they left it, whatever the window size.

## AL003 — A stack's column chooses split or stacked by its own width

**Status:** Accepted (Hongwei, 2026-12-18)

The stack's column is the content area beside the rail.

- **At least 700dp wide (split):** the stack's first page (the list) stays on the left, 280–480dp as the splitter has
  it today. The page on top is beside it, with the stack's bar over that column. The bar shows the back chevron once
  there is more than one page above the list.
- **Narrower (stacked):** one page at a time with back, as on phones.

Together with AL001 this makes three window ranges:
- **under 600dp:** capsule, stacked;
- **600–763dp:** rail, stacked;
- **764dp and up:** rail, split.

A narrowing window drops the list first and only then turns into the phone layout. The column reads its own width
(with the 8dp hysteresis), not the window's, so a future column narrows it the same way.

*Build note (al2, 2026-12-18; Hongwei agreed the same day):* the ask-AI side panel does not narrow the column. Where the conversation is too narrow
for it, the panel is already a drawer over the conversation (`ShellLayout::AskSideIsDrawer`). If the panel narrowed the
column, opening it could make the column stacked, and a stacked column closes the panel. (2026-12-24: the side panel
is gone; a chat asks the AI in its own AI mode.)

**Why:** Hongwei 2026-12-18: drop the list before the capsule. 700dp is today's 280dp list plus the 420dp conversation
minimum (UI_DESIGN_SYSTEM); with the 64dp rail that is the 764dp the window switch sits at now.

## AL004 — A pushed page opens in its stack's column

**Status:** Accepted (Hongwei, 2026-12-18)

A page pushed in the rail layout goes on the tab's stack:
- split: in the detail column, over the page that was there, with back;
- stacked: as the page on top.

It never covers the window, the rail and the list. Layers (sheets, dialogs, the picture viewer) and calls are not
pages and keep their places.

**Why:** the list stays usable beside a pushed page, and back returns to the page it came from.

## AL005 — One view file per piece, styled by its column's width

**Status:** Accepted (Hongwei, 2026-12-18)

The eleven `<key>_wide.rml` copies merge into their views, and `ViewCatalog::KeyForLayout` goes. The copies are chat,
composer, contacts, contact_detail, settings, ai_list, news_reader, group_list, people_picker, picture_send and
forward_progress.

A view tells narrow from wide by a class the shell sets from the width of the column it is in. It never uses the
layout's name. The phone-only and desktop-only classes in the settings sections are folded into the same width
classes.

Only the top level differs by layout: capsule or rail, and the root class that carries the platform's chrome
material.

**Why:** two copies drift ("Keep the two in step", chat_wide.rml), and a byte-copied block needs a test to stay equal
(contacts_wide). A piece that adapts to its width works in any column, including the 600–763dp rail layout that has
no wide copy.

## AL006 — Features open routes; the shell presents them

**Status:** Accepted (Hongwei, 2026-12-18); the seam is agreed with the present layer's owner before it changes

A feature asks for a route: open this chat, this contact, this settings section. It never asks for a layout-specific
place. Present code no longer checks the layout mode (Contacts, Settings, Chat and the people picker do today). How a
route shows is the shell's: a page on the stack, in the detail column or alone.

**Why:** the layout is the view's business. Today each feature carries both answers and the translation between
them.

## AL007 — The tab sets stay as they are

**Status:** Accepted (Hongwei, 2026-12-18, "for now")

- Capsule: three tabs (Home, Chats, Me). Contacts is a page pushed on the current stack (NV006).
- Rail: four tabs (Home, Chats, Contacts, Me).

The capsule and the rail share one list of tabs and mark which they show. Their markup is not written twice.

**Why:** the rail has room for Contacts and the capsule does not. Unifying the sets is a separate question.

## AL008 — The look follows the display and the input, never the device

**Status:** Accepted (Hongwei, 2026-12-18)

There is no phone look or desktop look. Two axes decide how things look, and the kind of device decides none of it:

- **The display** (capsule or rail, AL001) decides the window's chrome and what goes over the window: a page sheet or
  a centred card, an action sheet or a menu, the alerts and the result pill. The shell's root carries it
  (`shell-body--capsule` / `shell-body--rail`; rail.rcss is the rail's).
- **The input** (touch or pointer) decides what the hand needs: target sizes and density, hover, the right click,
  thin scrollbars, keyboard hints (`input--touch` / `input--pointer` on `#shell-columns`).

What the device can or cannot do is not a look and stays the device's: the camera, the clipboard, the window's own
frame and corners.

**Why:** a phone, a tablet and a computer each show a narrow or a wide window and take touch or a pointer; the box
around the screen tells neither. Supersedes DESIGN § 4's "the platform's chrome stays on the root class".

**For now:** `input--pointer` comes from being on a computer, until the input is detected. Rules in rail.rcss that
are the input's (density, hover, scrollbars) move under `input--pointer` one by one; an iPad in the rail layout shows
which.
