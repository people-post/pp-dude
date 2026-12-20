#pragma once

#include "present/document/Document.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace pp::dude::present {

/**
 * A received file the app reads (projects/in-app-reader IR001, IR004), by its sender's mime first, then its name:
 * application/pdf or `.pdf` is a PDF; text/markdown or `.md` / `.markdown` is Markdown; text/html,
 * application/xhtml+xml or `.html` / `.htm` / `.xhtml` is HTML (IR009); text/plain or `.txt` / `.text` is text. Any
 * other file (an office file, an archive, a picture) has no reader: none.
 */
std::optional<DocumentFormat> ReadableDocumentFormat(std::string_view mime, std::string_view file_name);

/** The largest file each reader reads (IR006): text, Markdown and HTML 8 MiB, PDF 64 MiB (its inflate budget). */
inline constexpr uint64_t kTextReadLimitBytes = 8ull * 1024 * 1024;
inline constexpr uint64_t kPdfReadLimitBytes = 64ull * 1024 * 1024;
uint64_t DocumentReadLimit(DocumentFormat format);

/**
 * The stored copy is encrypted in chunks, a little larger than the bytes in it (never smaller): over the limit by more
 * than this, it is too large whatever its sender declared.
 */
inline constexpr uint64_t kReadStoredOverheadSlack = 1'000'000;

/**
 * Too large to read (IR006), known before anything is decrypted: the sender's declared size over the limit, or this
 * device's stored copy (`stored_bytes`, encrypted) clearly over it.
 */
bool OverDocumentReadLimit(DocumentFormat format, uint64_t declared_bytes, uint64_t stored_bytes);

/**
 * The bytes as the reader reads them, when they agree with the format (IR004); none when they do not. A PDF has
 * `%PDF-` within its first 1024 bytes. Text and Markdown are UTF-8 (a byte order mark is taken off) with no NUL, or
 * UTF-16 LE or BE after its byte order mark (as Notepad saves it), converted to UTF-8 (an unpaired surrogate becomes
 * U+FFFD). HTML likewise, except that bytes that are not UTF-8 are read as windows-1252 when the page names it,
 * ISO-8859-1 or ASCII, or names no encoding (as browsers do); a page in another encoding is none. Takes the bytes by value: the caller hands them over, and nothing of them is kept but what is returned.
 */
std::optional<std::string> DocumentTextOf(DocumentFormat format, std::string bytes);

} // namespace pp::dude::present
