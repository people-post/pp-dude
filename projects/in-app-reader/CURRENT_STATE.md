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

Not yet: ir2 (PDF text from real files, fuzz targets), ir3 (pictures), ir4. Today's PDF reader says "no text" for most
real PDFs (subset fonts), with the page's "Open in another app".
