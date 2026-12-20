# In-app reader — phases

Ordering only; status in [CURRENT_STATE.md](CURRENT_STATE.md). One branch, a commit per step (one PR per project);
every step leaves the app working. Builds on the document page (`present/document`) from the licences page change.

- [x] **ir1 Text, Markdown and PDF attachments open on the document page.** The tap's decision (`AttachmentExit`)
  gains "read in the app" for those types (IR001); the size is checked first (IR006), then the bytes come from
  `StoredAttachmentPlaintext` on a worker, are checked (IR004, the text encodings with it) and parsed there, and the
  page opens with the blocks, which it keeps instead of the bytes (IR003). The page's bar gets "Open in another app"
  with its one-time note (IR002); an unreadable or too large file says so and offers it. Lock, sign-out and a profile
  switch pop the attachment pages and clear the model (IR008); AT_REST_ENCRYPTION says so. Today's PDF reader: a PDF
  it cannot read says "no text". Tests: a file over the limit never reads its bytes (a fake plaintext port counts the
  calls); the lock drops the page; a page shown again does not parse again.
- [x] **ir2 PDF text from real files.** Cross-references, object streams, the page tree, ToUnicode maps and the
  simple encodings, the other filters (design § PDF); a block per page; long documents shown a page at a time. Fuzz
  targets for the PDF, Markdown and text readers (IR005).
- [x] **ir3 Pictures in the app.** A picture viewer over the chat: fit, pinch and double tap to zoom, "Open in another
  app" and "Share…" on its bar. Decoded from memory, scaled to what the screen and the zoom can show (IR006); a format
  the decoder lacks keeps today's path behind the explicit item; IR008 holds for it too.
- [x] **ir4 The renderer decision** (IR007). With what ir2 reads from real files in hand. Decided 2026-12-20: no
  external renderer for now (they are large); PDFs stay read as text, with "Open in another app" for the look.
- [x] **ir5 HTML as a reader view** (IR009, added 2026-12-20). `HtmlBlocks` as in the design's § HTML; `.html`,
  `.htm`, `.xhtml`, text/html and application/xhtml+xml read on the document page; the encodings; a page with nothing
  without its scripts says so. Fuzz target and seed corpus. Tests: scripts, styles and remote pictures leave nothing;
  deep nesting and unclosed tags stay bounded.
- [x] **ir6 Our own documents read cleanly.** PDF: CJK radical and stroke code points in a page's text become the
  unified ideographs they stand for (`CjkRadicals`: Unicode's EquivalentUnifiedIdeograph, and the door radical's
  regional form by the catalog's `/Lang`: 户 zh, 戸 ja), so search and copy get them too (Chrome's PDFs map about one
  Chinese character in seven there; both of our documents now read as poppler reads them). HTML: a space between a
  heading's number label and its title; sibling `span`s stay joined (rich-text exports cut words into spans), so a
  document of ours that wants two pieces apart puts them in blocks. Tests: a small PDF made the way Chrome makes them
  (Type 3 fonts, radicals in the ToUnicode map); the label, and the spans that must stay joined.
- [x] **ir7 Inline marks and tables** (IR010). Blocks gain inline runs (bold, italic, code) and a table kind (rows,
  cells, header cells, clamped spans); the HTML and Markdown readers fill them; the view writes the markup for them
  with every text escaped. Fuzz targets cover the new kinds. Tests: a hostile table stays bounded; `{{` in a file
  shows as text; a wide table scrolls on its own.
- [x] **ir8 Figures** (IR010). The inline-SVG allowlist and its bounds; the figure drawn in the app's fonts at a capped
  size; its own fuzz target; a hostile-input review round before merging.
- [x] **ir9 PDF paragraphs.** A page's lines rejoined into paragraphs where the text runs on (the line reaches the
  right edge and the next starts at the left at the usual step); Chinese and Japanese joined without a space.

Each step updates docs/ui/WINDOW_SHELL.md (or the chat docs) for what it changes, and
[AT_REST_ENCRYPTION](../../docs/contracts/AT_REST_ENCRYPTION.md) where a view file is no longer made.
