# In-app reader — current state

2026-12-19: design proposed (IR001–IR008); direction agreed by Hongwei.

**ir1 built (local branch, not pushed).** A tap on a ready text, Markdown or PDF attachment reads it on a document page
on every platform (`AttachmentExitKind::Document`, `AttachmentTap::Read`); a computer no longer offers to save such a
file on a click ("Save as…" stays in its menu). `AttachmentReadFlow` checks the declared and stored sizes before
anything is decrypted (`OverDocumentReadLimit`), reads `StoredAttachmentPlaintext` on a worker, checks the bytes
(`DocumentTextOf`: the PDF header, clean UTF-8, UTF-16 after a byte order mark) and reads them into blocks there. Every
document page now keeps blocks (`ReadDocument`), never bytes, the licences' too. "Open in another app" is the bar's
item on phones (`document_bar`) and the page's own row in a split column; its first use asks once
(`open_elsewhere_note_seen`, a profile preference). The lock, a sign-out and a profile switch drop the attachment pages
(`DocumentPages::DropAttachmentPages`) and any read still on its worker (`AttachmentReadFlow::Forget`).

**Fuzz targets built (IR005).** `PP_FUZZ` (clang) builds a libFuzzer target per reader in
`src/present/document/fuzz` with a seed corpus; the sanitizer job runs each for 60 s (docs/ops/BUILD.md, Fuzzing).

**ir3 built: pictures open in the app's viewer.** `view/picture/PictureViewerPage` is a full-screen dark
page (`picture_viewer.rml`, edge to edge on phones and on a desktop computer; an iPad's expanded layout keeps the framed
panel): the bar has close, the file's name, "Open in another app" and Share (each shown only when offered); the picture
is fitted (`PictureViewFrame`) and drawn by `ElementPictureViewer` from the shared pixels, never copied, with a note in
its place when there are none. One finger pans when zoomed, two zoom about their midpoint, a double tap zooms in about
the tap or back (the shared `view/touch` module: `SurfaceTouch` with `DoubleTap`, SDL timestamps); the mouse drags,
the wheel zooms at the pointer, a double click zooms in or back. While a finger (or the mouse button) is down the
picture is looser: a pinch goes below the fit (half rate, down to half size) and a drag at the fit pulls it up or
down; let go, both spring back, and a pull of 96 dp or more closes the page. The left 28 dp edge strip is left to the
shell's swipe back, which closes it. The close button, the back key, a swipe and a pull tell the
owner (`dismissed`); `Close` and a replacing `Open` do not.

**After the first iPhone test (2026-12-20).** Pinch zoom worked, but the stop at the fit read as "nothing happens",
and dragging a fitted picture did nothing: the pull and the spring back above answer both. The bar's icons were
invisible in the light theme (the phone's round-button label colour won over the viewer's white, three classes to
two; the avatar crop's close button had the same rule): fixed, with a test on the light theme. Pushed
phone pages (`nav-bar-scroll`: a file read in the app, settings pages, the contact page) now follow a drag and spring
back even when they fit, as root pages do.

**Profile photos use the viewer (2026-12-20).** One picture behaviour everywhere: a tap on the user's own photo (Me,
on a phone) or on a contact's (the contact page) opens it in the picture viewer, titled with the person's name, with no
bar items. `PictureViewerController::OpenPhoto` reads the stored icon (a plain local file, `ReadFileWithin`, at most
64 MiB) and decodes it on a worker (`ReadProfilePhoto`, the chat's decoder `DecodeViewerPicture`); a `Close` or another
`Open` before the answer wins. A tap no longer closes the photo: the close button, the back key, the edge swipe and a
pull do. The avatar view (`AvatarViewController`, `avatar_view.rml`) is gone; the avatar crop page stays.

**ir3 present side.** A tap on a ready picture is `AttachmentTap::ViewPicture` on
every platform. `AttachmentReadFlow` (`AttachmentReadKind::Picture`) checks the sizes before decrypting (64 MiB),
decrypts into memory on a worker and decodes there (`DecodePictureBytes`: EXIF upright, refused above 64 MP from the
header, scaled to a 4096 px long side, premultiplied RGBA); the bytes are dropped there and only the pixels reach the
viewer (`ReaderPagePorts::open_picture`), with "Open in another app" and "Share…" (`PictureViewCallbacks`). A format
the decoder lacks (HEIC, WebP) or a picture over the limits opens the viewer with its note and the offer. The lock
closes the viewer (`close_all`). `PictureViewerController` (present/picture) binds the page in the app: it hands it
the pixels shared, the note in the user's language, the bar's items, and the fingers (`FeedSurfaceTouch`) only while
it is open. An AI question's picture keeps the system viewer.

**ir2 PDF reader built.** The reader reads a file's structure
(`PdfObjects`: cross-reference tables and streams, /Prev, object streams, a scan for `n g obj` where those are missing
or wrong), pages in the page tree's order with the forms they draw, strings through their fonts (`PdfFonts`: ToUnicode,
the standard encodings and Differences, Unicode CMaps) and the other filters (`PdfFilters`). Lines and spaces follow
where the text is placed. An encrypted file says it can't be shown. Every walk is bounded (IR005). A review with
crafted files found nine ways a small file could still crash, fill memory or hang (loads nested across objects, a
stream copied per listing, a font rebuilt per form drawn, a lexer sent back over the same bytes, unclosed strings,
codespace ranges, an object stream's wrong indices, nested arrays in a content stream, huge numbers cast); each is
bounded now, with a test, and small versions are seeds in the PDF corpus. A second pass found two more hangs (a filter
that writes nothing, listed a million times; a long string copied per lookup), bounded the same way, and made a code's
length in a composite font a few lookups. A third, a fuzz run on the branch, found a form that draws itself 100 times,
nested 8 deep: each draw lexed its bytes again (2 KB, 24 s under ASan); reading a stream again has its own budget now
(4 MiB, about a second). Five minutes of the fuzz target under ASan and UBSan found nothing. Files from pdfLaTeX,
LibreOffice (Chinese, Japanese) and Ghostscript read as their text; they are seeds in the PDF corpus.

**ir5 built (IR009, added 2026-12-20).** An HTML file (text/html, application/xhtml+xml, `.html`, `.htm`, `.xhtml`)
is read on the document page as a reader view (`HtmlBlocks`, `DocumentFormat::Html`): headings, paragraphs, line
breaks, items, quotes, `pre`, tables as rows of text, rules; scripts, styles, frames, objects, forms' controls, SVG
and the head dropped; nothing fetched or run. Bytes that are not UTF-8 are read as windows-1252 unless the page names
another encoding. A page only its scripts fill says so (`document.html_needs_scripts`). Fuzz target
`html_blocks_fuzz`. Links show as their words until blocks have inline links.

**ir6 built: our own documents read cleanly.** A PDF's CJK radical and stroke code points become the ideographs
they stand for (`CjkRadicals`, by the catalog's `/Lang`); our two Chrome-printed documents read as poppler reads them.
An HTML heading's number label is set apart from its title; sibling spans stay joined.

**ir7 built: inline marks and tables (IR010).** HTML and Markdown keep bold, italic and code, and tables as tables
(header cells, spans, a caption above); the view writes the page's markup for them with every text escaped
(`DocumentMarkup`), and a wide table scrolls on its own. The fuzz targets check the blocks and that the markup gives
back exactly the document's text. Our two HTML documents show their tables (with their row spans) and bold.

**ir8 built: figures (IR010).** An HTML page's inline `svg` is a figure block: read through its own allowlist into
nodes, every value read and written again, `use` drawn by copying what it names, markers, patterns and gradients kept by
their ids, and bounds on what it keeps and on what the renderer draws (DESIGN § Structure, Figures). The view writes the
app's `svg` with everything escaped, its text in the app's fonts, on white and untinted in both themes. A fuzz target of
its own reads any bytes and has the renderer draw what it keeps. Our two HTML documents' five figures draw as in a
browser (`scripts/dev/page_shot.sh`). The hostile-input review round IR010 asks for (2026-12-20) found no injection and
no external load, and seven ways to make a figure cost far more than its bounds meant (markers on rects, text in
markers, dashed curves huge in their own units, stacked glyphs, opacity on many shapes, reflected curve points, a long
points list copied); each is bounded now, with a test, and the review's inputs draw in milliseconds (DESIGN § Structure,
Figures).

**Long documents drawn a window at a time (ir2).** The document page draws at most four chunks of a document (16 KiB
of text or 50 blocks each) and moves that window as the reader scrolls near either end (`DocumentWindow`); a space as
tall as the chunks left above stands in their place, so the view does not jump. Every document page has it: text,
Markdown, HTML and PDF. Tests: the rule alone, and the real page on the real stylesheets scrolled down and back up
with the line in view kept in place.

**ir9 built: PDF paragraphs.** A page's lines are joined back into paragraphs where the text runs on, each paragraph a
block of its own (DESIGN § PDF): our two Chinese documents, a Chrome-printed page and a LaTeX one read as paragraphs,
with tables, short lines, indented starts and two-line labels kept as drawn, and the gaps between paragraphs drawn
(`scripts/dev/page_shot.sh`). Chrome's files have their paragraph gaps read too (their page is turned over).

**A simple view says so.** An attachment's HTML or PDF page says above its text that it is a simple view kept in the app
for privacy, and that another app shows everything but gets a copy (DESIGN, "A simple view says so"); English and
Chinese drawn (`scripts/dev/page_shot.sh ... attachment FILE`, `--language`).

**ir4 decided (IR007, 2026-12-20):** no external PDF renderer for now; renderers are large. Every phase is done.

Tried on an iPhone: pinch zoom (2026-12-20); the pull and the edge swipe are not yet tried on a device. Not tried:
trackpads.
