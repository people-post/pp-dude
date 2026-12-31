#pragma once

#include "core/people/card/CardView.h"
#include "view/chat/TranscriptMarkup.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * What a person is told about a card file (pp-specs contracts/sharing/CARD.md) that names nobody to message: a card of
 * keys (a ledger key, a relay host's keys, a ledger account), or one that does not read. A card that names someone goes
 * to the add-contact question instead (ContactsController::AskToAddInvite); this is for the rest, so opening such a file
 * always says something.
 */
struct CardFileNote {
  /** The card read, with at least one entry: it is a card of keys. False: it does not read (or holds nothing). */
  bool readable = false;
  std::string title;
  std::string body;
  /** For the log (never a name or a key): entries shown, left out (their check failed), and skipped (not read here). */
  size_t shown = 0;
  size_t dropped = 0;
  size_t skipped = 0;
};

/** A card file is at most this large (pp-specs CARD.md): a larger one is never read whole. */
inline constexpr size_t kMaxCardFileBytes = 128 * 1024;

/** The text looks like a card file (a JSON object), not a link or a card's text form: what a `.ppcard` holds. */
bool LooksLikeCardFile(std::string_view text);

/**
 * Reads `text` as a card file the way an app that shows contacts does (core ReadCardFileChecked at `now_ms`) and words
 * what it holds: each entry with its fingerprint, how many were left out and how many this app does not read. The
 * card's name is the holder's word, shown as written. A `messaging` entry is worded too (its fingerprint), for a card
 * whose locator could not be made.
 */
CardFileNote NoteOfCardFile(std::string_view text, int64_t now_ms);

/**
 * What a card file holds, read on a worker (no words: those are the UI thread's): core ReadCardFileChecked at `now_ms`,
 * then ViewOfCard. None when it does not read.
 */
std::optional<CardView> ReadCardFileView(std::string_view text, int64_t now_ms);

/**
 * A read card file's face in a chat (TranscriptCardFile, its message id and time left for the caller): an account's
 * card when it has a `messaging` entry that was not left out (its name: the verified account card's, else the card's);
 * else a card of keys, by its first key with a fingerprint (what it is: a ledger key for its role, a relay host's keys), and how many
 * more keys follow. None when there is neither: the plain file card stays.
 */
std::optional<TranscriptCardFile> CardFileFace(const CardView& view);

} // namespace pp::dude::present
