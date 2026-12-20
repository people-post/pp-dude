# In-app reader — decisions

Proposed 2026-12-19 (IR008 and the size check before decrypting from review the same day), direction agreed by Hongwei the same day (read attachments in the app: another app on the
device is a leak). The defaults below stand unless changed.

## IR001 — A file the app can read opens in the app

Text, Markdown, PDF and pictures open in the app on every platform, iOS too (one behaviour; QuickLook stays as the
explicit item). On a computer this replaces the save dialog a click opens for such a file; "Save as…" stays in the
menu. Videos, and sound files the app does not play, stay on the system player for now.

## IR002 — Another app only when the user asks

"Open in another app" is an explicit item on the reader's bar, said once, the first time, what it means. A file the
reader cannot show offers the same item; nothing falls back to another app by itself.

## IR003 — The plaintext stays in memory, briefly

The reader takes the bytes from `StoredAttachmentPlaintext` and parses them on a worker, once, and drops them there;
the UI thread gets only the parsed blocks, which the document page keeps per page (not the bytes) and shows again
without parsing. No view file is made for a read.

## IR004 — The bytes must agree with the name

The type comes from the sender's mime and file name; the bytes are checked: a PDF's header; for text, UTF-8 (a byte
order mark allowed) with no NUL, or UTF-16 LE or BE after a byte order mark, converted; a picture that decodes. A file
that does not agree is shown as unreadable.

## IR005 — Readers are bounded and fuzzed

Every reader bounds its work and memory for any input, has a fuzz target, and runs under the sanitizer job.

## IR006 — Size limits, checked before decrypting

Text and Markdown 8 MiB, PDF 64 MiB (its inflate budget stays 64 MiB). The limit is checked from the declared size and
the stored copy's size before anything is decrypted, never after reading the bytes. Over a limit, the page says the
file is too large to show here and offers IR002's item. A picture is decoded scaled to what the screen and the zoom
can show, not at full size (its numbers in ir3).

## IR007 — No PDF renderer without its own decision

PDFs are read as text (ir2). A renderer (pdfium) is decided after ir2, with the third-party repository's owner and
Hongwei: its build on every platform, its size, its licence notices. Encrypted PDFs likewise: out of scope, and the
crypto primitives they need (pp-cpp-crypto has them, with no app-facing API) are the crypto owner's call.

Decided 2026-12-20 (ir4, Hongwei): no external renderer for now. The renderers available are large; the app's own
readers (text, structure, figures) and "Open in another app" cover a PDF. A new need opens this again.

## IR008 — Nothing read outlives the lock

A document read from an attachment is plaintext in memory. The profile's lock, a sign-out and a profile switch pop
every attachment's page and clear the document model, as they wipe `blobs_view/`
([AT_REST_ENCRYPTION](../../docs/contracts/AT_REST_ENCRYPTION.md), updated in ir1).

## IR009 — HTML is read, not rendered

Added 2026-12-20 by Hongwei. An HTML file is read into the document page's blocks like Markdown (a reader view):
headings, paragraphs, line breaks, lists, quotes, preformatted text, tables as rows of text, rules. No script runs
(the app has no engine, and an email client runs none either); `script`, `style`, embedded frames and objects, forms
and every attribute are dropped; nothing is fetched (a remote picture, font or style sheet tells the sender the file
was opened). Its look (layout, colours, fonts) is not kept: "Open in another app" is there for that. A page that only
a script fills says so. The markup is never handed to the app's own markup engine (its attributes bind app actions),
and a system web view would be its own decision, like IR007. Size limit 8 MiB, as for text.

## IR010 — HTML structure is laid out by markup the app writes

Added 2026-12-20 by Hongwei; amends IR009. The reader view keeps the structure our own documents depend on: tables,
bold and italic, and diagrams drawn inline (`svg`). The file is still read only by the app's own reader
(`present/document`), which keeps an allowlist of elements and drops every attribute but the few it reads itself
(`colspan`, `rowspan`, `start`; an SVG's own allowlist below). From what it read, the view writes the app's own markup
for the engine: its own elements and classes, every text escaped (`{{` is never bound). The file's markup never
reaches the engine; IR009's other rules stand (nothing runs, nothing is fetched, its look is not kept).

- Inline marks: `b`/`strong`, `i`/`em`, `code` within a block. Their depth is bounded; deeper marks keep their text.
- Tables: rows and cells laid out as a table, header cells marked; `colspan` and `rowspan` read, each clamped to 16,
  at most 4096 cells a table (the rest as text). A table wider than the page scrolls sideways on its own.
- Figures: an inline `svg` is kept through its own allowlist (shapes, paths, text, groups, gradients and markers
  defined in it; geometry, paint, stroke, opacity, transform and text attributes), with no `href`/`xlink:href`, no
  `image`, `foreignObject`, `style`, `script`, animation or `url()` other than a reference to its own `#id`, and no
  `use`. Path data, element count and depth are bounded, and the drawn size is capped before it is drawn. Its text is
  drawn in the app's fonts. A figure's `figcaption` stays a paragraph under it.
- Markdown gets the same inline marks and tables.
- Limits (IR005): the new block kinds go through `SplitLongBlocks`, and the HTML, Markdown and document fuzz targets
  cover them; the SVG allowlist has a fuzz target of its own and a hostile-input review round before it is merged,
  as the PDF reader had.

