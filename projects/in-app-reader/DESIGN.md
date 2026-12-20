# In-app reader — design

## Goal

A received file the app can show is shown in the app. Its plaintext goes to no other app on the device unless the
user asks for that, each time. This extends [privacy](../privacy/DESIGN.md) to one more party: the other apps on the
device.

## Today

A tap on an attachment card (`ChatController::TapAttachment` → `OpenAttachment`) decrypts the file to its view file
under `blobs_view/` ([AT_REST_ENCRYPTION](../../docs/contracts/AT_REST_ENCRYPTION.md)) and hands that file to the
system (`PlatformOpenFile`):

| Platform | What happens | What leaves the app |
|---|---|---|
| Windows, macOS, Linux | The default app for the type opens the view file (a `file://` URL) | The file, to whatever app is the default: it can keep it, list it in recent files, index it (Spotlight, Windows Search), make thumbnails, sync it, report it |
| Android | `ACTION_VIEW` with a FileProvider link (`cache/open/`) | The same, to the app the user or the system picks |
| iOS, iPadOS | QuickLook inside the app (`PlatformOpenFile_Ios.mm`); "Open in…" for a type it cannot preview | QuickLook's own system process; another app only from "Open in…" |

Pictures and videos go the same way. On a computer a click on a plain file saves it (`AttachmentExit`,
`AttachmentTap::Save`). "Save as…" and "Share…" are explicit ways out, and stay.

## Shape

**One path for a file the app can read** (IR001). A tap on an attachment the app has a reader for opens it in the
app, on every platform:

- Text, Markdown, HTML and PDF: the document page (`present/document`, the page the licences and the Help texts open on).
  The title is the sender's file name.
- Pictures: a picture viewer (ir3), the picture fit to the screen, pinch and double tap to zoom (on a computer, the
  wheel and a double click), panned when zoomed, up to two screen pixels a picture pixel (at least 4x). A pinch below
  the fit and a drag at the fit move the picture while held and spring back on release; a drag far enough up or down
  closes the page, and so does the edge swipe. A dark full-screen page, edge to edge on a desktop computer too; its bar
  has close, the file's name, "Open in another app" and Share. A profile photo (the user's own, a contact's) opens in
  the same viewer, titled with the person's name, with no bar items.
- Everything else (videos, sound files the app does not play, archives, office files, a picture format the decoder
  lacks): as today, until it has a reader.

**Another app only when asked** (IR002). The reader's bar has "Open in another app" (iOS: QuickLook, under the same
item). The first use says, once, what it means: the other app gets a copy it can keep. When the reader cannot show a
file (a PDF with no readable text, a file over the size limit, bytes that are not what the name says), the page says
so and offers the same item. Nothing falls back to another app by itself.

**A simple view says so** (added 2026-12-20 at Hongwei's suggestion). An attachment's HTML or PDF page says above
its blocks, in a quiet line, why it looks plain: a simple view kept inside the app so the file stays private, its text
and structure but not its full look, and that another app shows everything but gets a copy (`document.simple_view`,
`ReadDocument::simple_view`). Full support of either format would mean a web engine or a PDF renderer (IR007, IR009):
the trade is privacy and a small, bounded reader against the file's look. Text and Markdown are shown whole and say
nothing; the app's own pages (licences, Help) have no other app to offer and say nothing.

**Size first, then bytes in memory** (IR003, IR006). The size limit is checked before anything is decrypted, from
the declared size (`AttachmentInfoForMessage`) and the stored copy's size (`AttachmentStoredBytes`): a 2 GB video
renamed `.txt` is refused without reading it. Then the reader reads the plaintext with `StoredAttachmentPlaintext`
(comms' `ConversationsFacade`: decrypted into memory, not written anywhere) and parses it on a worker, once. The bytes
are dropped there; the UI thread gets only the parsed blocks, and the document page keeps those blocks as the page's
route (NV005), so a page shown again is refilled without parsing and without the plaintext. No view file is made for
a read: a file over 4 MiB, which today gets a plaintext view file on its first open, never gets one when it is read
in the app. (The licences and the Help texts, small and shipped with the app, keep opening from their bytes.)

**Nothing outlives the lock** (IR008). A document read from an attachment is plaintext in memory, as a view file is
plaintext on disk: the profile's lock, a sign-out and a profile switch pop every attachment's page and clear the
document model, as they wipe `blobs_view/`.

**Type from the name, checked against the bytes** (IR004). The sender's mime and file extension pick the reader
(`DocumentFormatOfName`, the picture mimes `AttachmentExit` uses); the bytes must agree: a PDF starts with `%PDF-`
within its first 1024 bytes; text is UTF-8 (a byte order mark allowed) with no NUL, or UTF-16 LE or BE after its byte
order mark (as Notepad saves it), converted; a picture decodes. A file that does not agree is shown as unreadable
(IR002's offer).

**Readers parse untrusted input** (IR005). Each reader bounds its work and memory whatever the bytes (the PDF reader's
limits, over the whole file: bytes decoded, bytes the lexer walks, the memory its values take, loads nested inside
loads, fonts and their entries, forms drawn; and per value: depth, operands and items kept, string length; an
unfiltered stream is read in place, a stream is decoded once however often it is listed, a filter's input counts as
walked, and a value's bytes are shared, never copied per lookup), gets a fuzz target, and runs in the sanitizer job. Size
limits per format (defaults, IR006): text and Markdown 8 MiB, PDF 64 MiB, a picture 64 MiB; a picture of more than 64 million pixels is refused (from
its header before decoding when it says), and one is decoded scaled to a long side of 4096 px (what the screen and the
zoom can show), never kept at full size when larger.

**Long documents** (ir2). The document page draws a long document a window at a time (`DocumentWindow`, view). Its
blocks are cut into chunks of 16 KiB of text or 50 blocks (a PDF paragraph is one block), and at most four chunks are
drawn: never more than 200 blocks or about 96 KiB of text, as the readers cut any block over 8 KiB
(`SplitLongBlocks`: a text with no empty line, a long table, a dense page) at a line break or a space. The next chunk is drawn a viewport before the reader gets
to the end of what is. When the window is full its first chunk goes, and a space as tall as it was, measured before it
goes, takes its place, so nothing on the screen moves; scrolling back draws it again in the space's place. The blocks
stay in memory as the page's route (NV005); only what is drawn is windowed. The same document shown again (its page
back on top) keeps its window.

## PDF: how far text gets

The reader built for the licences page read the text of plain and Flate content streams in file order, with strings
in simple fonts. Most PDFs made by word processors, browsers and LaTeX use subset fonts whose strings are glyph codes:
their text needs the font's ToUnicode map. ir2 makes it read real files (`PdfObjects`, `PdfFilters`, `PdfFonts`,
`PdfText`):

- the cross-reference table and streams, object streams (PDF 1.5) and indirect references;
- pages in the page tree's order, each page's content streams and resources;
- fonts: ToUnicode maps (`bfchar`, `bfrange`), the standard encodings and `Differences` for simple fonts;
- filters: ASCII85, ASCIIHex, LZW and the PNG predictors beside Flate;
- a block per paragraph (a block per page until ir9), a rule between pages;
- bounds (IR005): every walk, and the content read: each stream once (what the filters may write, and as much again
  stored unfiltered), and read again (a form drawn again, a part two pages list) only within 4 MiB, as re-lexing is
  the cost a small file can multiply. A 2 KB header drawn on every page is read on 2000 pages.

ir9 rejoins a paragraph's lines (`Rejoined` in `PdfText`): a page's text came as the lines it was drawn in. A line
runs on into the next when the next is drawn at the usual step below it (its column's, else the page's), in the same
size and direction, starts no further in, and begins with a word that would not have fitted at the end of the line:
the line reaches the right edge (the edge its column's lines reach, else the page's, each when two lines of three or
more reach it). Joined with a space; with none after a hyphen (a soft hyphen goes), between two Chinese or Japanese
characters, or beside full-width punctuation; between Chinese and a Latin word or a number a space stays. A line with
a gap of more than two em in it is a table's row and keeps its lines. "Below" is up the glyphs' own way, so a file that
turns its page over (Chrome's) has its paragraph gaps read too. Indented first lines start a paragraph; a list item's
hanging indent keeps its lines. Each paragraph is a block of its own, so the gaps between them are drawn (the engine
draws no empty line inside a block).

Not in ir2: layout (columns, tables) beyond line order, pictures inside a PDF, forms, and encrypted PDFs (even with an
empty password). Those would need RC4, AES-CBC, MD5 and SHA-256 from pp-cpp-crypto (its BoringSSL has them; there is no
app-facing API for them): out of scope, and the third-party and crypto owner's call if wanted later. An encrypted PDF
is shown as unreadable, with IR002's offer.

How a page looks (fonts, drawings, pictures) needs a renderer. pdfium (BSD-style licence) was the candidate; MuPDF
is not (AGPL). IR007 held one off (ir4, 2026-12-20): renderers are large, so a PDF is read as text, and another app
shows its look when the user asks.

## HTML: a reader view (IR009)

An HTML file (text/html, application/xhtml+xml, `.html`, `.htm`, `.xhtml`) is read into blocks by a small, tolerant
reader in `present/document` (`HtmlBlocks`), one pass, no tree kept: a stack of open elements bounded in depth.

- Bytes: UTF-8 or UTF-16 after a byte order mark as for text (IR004). Bytes that are not UTF-8 are read as
  windows-1252 when the page names it, ISO-8859-1 or ASCII (its `<meta charset>`), or no encoding, as browsers do; a
  page in another encoding (Shift JIS, GBK, ...) is unreadable, with IR002's offer. A NUL makes it unreadable.
- Blocks: `h1`–`h6` headings (4 to 6 show as 3); `p` and the other block elements break paragraphs; `br` keeps a line
  break (a Lines block); `li` an item with "•" or its number (`ol start`); `blockquote` a quote; `pre` code with its
  spaces; a table a Table block (below); `hr` a rule. White space is collapsed outside `pre`.
- Text: character references (numeric and the common named ones) decoded; a picture shows its `alt` text in
  brackets; a link keeps its words (a tappable link waits for inline links in blocks). Bold, italic and code are kept
  (below). A heading's leading number label (a first `span` with the title after it) gets a space before the title;
  other sibling `span`s stay joined, as rich-text exports cut words into them.
- Dropped with their content: `head` (its `title` too: the bar shows the file name), `script`, `style`, `template`,
  `noscript`, `iframe`, `object`, `embed`, `math`, `canvas`, `select`, `textarea`, `button`; an `svg` too unless it
  is a figure (below), and always in a table cell.
- Nothing is fetched, nothing runs. A page with no text left says it shows nothing without its scripts, with IR002's
  offer.
- Bounded (IR005): one pass over at most 8 MiB, open elements at most 256 deep (deeper tags are ignored, their text
  kept), and a fuzz target in the sanitizer job.

## Structure the app lays out (IR010)

A block carries its inline styles and, for a table, its cells; the page draws them from markup the view writes.

- Styles: `DocumentStyleRun`s (from a byte on, bold, italic and code as bits), at most 1024 a text (the rest plain).
  HTML: `b`/`strong`, `i`/`em`, `code`/`kbd`/`samp`/`tt`, each counted at most 32 deep; none inside `pre`. A space
  between two styles is in what both share (`at <b>8 am</b> and` bolds no space). Markdown: `` `code` ``, `**bold**`,
  `*italic*` (or `_`, never inside a word; three marks both), over a line's end too; an emphasis never closed and a
  mark after a backslash are their characters; links and images by their words. Linear in the text whatever it holds.
- Tables (`Kind::Table`): rows of `DocumentCell` (text, styles, header, `colspan`, `rowspan` clamped to 1..16); the
  block's text is the same rows, cells split by " | ". HTML: `td`/`th` of the outer table (an inner table is its
  cell's text), an empty cell keeps its place, the `caption` a paragraph above. Markdown: a header row, its `|---|` row,
  then rows; `\|` is a pipe in a cell. A table of more than 4096 cells, or Markdown lines with no `|---|` row, is shown
  as its text (a code block).
- Long blocks (`SplitLongBlocks`): a styled text's runs go with its parts; a long table is cut between rows into
  tables (a row span stops at its part's end); a row too long for a block alone is shown as text. A table's cells
  count beside its text, 32 bytes each (`kDocumentCellBytes`), as each is laid out even when empty: a block holds at
  most 256 cells, and the page's window counts them the same way (`kTableCellBytes`), so a page of empty cells never
  lays out more than a few thousand at once.
- The page (`view/document/DocumentMarkup`): plain blocks are bound as text, as before. A styled block or a table is
  drawn from markup the model writes for the rows in the window only: the app's own elements and classes
  (`document-bold`, `document-italic`, `document-code`, `document-table`, `document-cell`), every byte of the
  document's text escaped (EscapeRml: `&`, `<`, `>`, `"` and the braces), spans written by the app from numbers. Bold
  is Inter's; the app has no italic or monospace face yet, so italic stays upright and code is set off by a fill. A
  table wider than the page scrolls sideways inside its block; a cell breaks its text at spaces only. The engine shares
  auto columns alike, so the markup gives each column a width by its longest text (estimated in ems, a wide character
  one): a short column (at most 6 ems) keeps its text on one line while the short ones fit in 14 ems together, the
  others share the rest by their texts (3 to 16 ems each, as flexible shares).
- Fuzz targets: the HTML and Markdown targets check every block (runs in order inside their text, cells and spans in
  bounds, parts within the block size) and that the markup written for it, its tags taken out and entities decoded, is
  the document's text again with no brace in it.
- Figures (`Kind::Figure`, `present/document/SvgFigure`): an HTML page's inline `svg` (its end tag found by counting
  `svg`s inside it) is read through the figure allowlist into a tree of nodes; the block's text is the figure's words.
  One drawn smaller than 48 dp on both sides is an icon and is dropped as before (a space in its paragraph); one larger
  than 960 dp is drawn smaller, its shape kept, and the page draws it no wider than itself.
  - Kept: `g`, `path`, `rect`, `circle`, `ellipse`, `line`, `polyline`, `polygon`, `text`, `tspan`, gradients and
    their `stop`s (64 a gradient), `marker`, `pattern`; `a` is a group, its link dropped. Their geometry, paint,
    stroke, opacity, transform and text attributes, each value read and written again: numbers (seven digits, a `.`
    whatever the locale; "px" and "%" only), path data (a command and its numbers, a path cut at its first error as a
    browser draws it), transforms (one `matrix()`), colours (hex, `rgb()`, a name, `currentColor`), keywords from a
    list. `font-family` is never kept: the view names the app's.
  - `use` is drawn by copying in its place the `symbol` or element its `#id` names (a group with the use's position
    and the symbol's view box as a transform), so no `use` reaches the renderer; another file's is never fetched, a
    use inside what it names draws nothing, and copies count toward every bound below.
  - Markers, patterns and gradients are written once in a `defs` of their own, with their ids; a paint or a marker
    that names anything else (an id the figure has not kept, a clip, another file) is `none`, or its fallback colour.
    Nothing else keeps an id. A pattern is kept only in `userSpaceOnUse` units, with no `href`.
  - Left out with their content: `style`, `script`, `image`, `foreignObject`, animation, `clipPath`, `mask`,
    `filter`, `title`, `desc`, a nested `svg`, and anything else; `href`, `class`, `style` and event attributes.
  - Bounds, so a hostile figure costs what a large one does. Read: 1 MiB, 8192 elements, 256 open (past them, no
    figure). Kept: 2048 nodes (copies counted), 32 deep, 8 KiB of text, 32768 path segments and points, at most 64 K
    visits (uses of uses that draw nothing still end). Space: every point within eight times the figure's larger side
    of its centre, through the transforms (a matrix stretching more than 10^6 or less than 10^-6 is dropped), and every
    length, stroke width and font size checked the same way: an element out of reach is left out, an inherited stroke
    width out of reach drops the stroke. Drawing: 64 K dashes a figure (a line past them is solid), a marker no larger
    than the figure and drawn only at a line's ends (`marker-mid` is dropped), a pattern's tile no larger than a quarter
    of the figure, 16 K marker and pattern nodes drawn in all (past them, none), four layers of group opacity deep and
    64 in the figure (past them, opaque). From the hostile-input review (2026-12-20): a rect, circle or ellipse that
    inherits a marker says none (the renderer would draw markers on every shape, unchecked); a marker or pattern holds
    no text and no opacity (drawn again at each use, counted once); the control point an `S` or `T` reflects is checked
    and measured as any other; dashed lengths in their own units come to 2^20 at most (the renderer cuts a curve for
    dashes at a quarter of a unit there); the glyphs cover 16 figures at most (each an em square); a `points` list is
    read only as far as the segments left. The renderer allocates a pattern's tile and dashes a line without bounds of
    its own: these keep its time and memory to a large figure's.
  - The page: the view writes the app's `svg` (class `document-figure`, the size and view box) and the nodes as
    elements of their names, every value and text escaped as for tables; a name must be a letter, then letters,
    digits and `-`. Each `text` names the app's family: Inter (`pp-figure`), or Noto Sans SC for a text with a
    character of three UTF-8 bytes or more (`pp-figure-cjk`); the renderer gets these faces from the app's font files
    when the first figure is shown (present's `LoadFigureFonts`, from the bytes `view::FontFileBytes` keeps). A figure
    is drawn on white and untinted in both themes (`x-figure-paper`): documents' diagrams are drawn for paper, and the
    app tints its own svg icons. A figure counts a whole block (8 KiB) and a whole window chunk (16 KiB), so few are
    drawn at once.
  - Fuzz: `svg_figure_fuzz` reads any bytes as an inline svg, checks the figure (bounds, only the allowlist's names,
    no `href`, `style`, `class`, event or `font-family` attribute, no `url()` but `#id`, its markup's tags well formed
    and every value escaped, its text the figure's), then has the renderer draw it at a quarter of its size; the HTML
    target checks every figure it finds the same way.

## What changes for the user

- A text, Markdown, HTML or PDF file and a picture open in the app on every platform, not in another app.
- On a computer a click on such a file opens it instead of asking where to save it; "Save as…" stays in its menu.
- Another app gets the file only from "Open in another app", "Share…" or a saved copy.
