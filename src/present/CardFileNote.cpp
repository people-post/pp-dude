#include "present/CardFileNote.h"

#include "core/people/CardMessaging.h"
#include "core/people/AvatarGlyph.h"
#include "core/people/card/CardView.h"
#include "view/ViewSystem.h"

#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

/** One shown entry's line, or empty for one that is not shown on its own line (skipped, dropped). */
std::string EntryLine(const CardEntryView& entry) {
  if (entry.status == CardEntryStatus::Skipped || entry.status == CardEntryStatus::Dropped) {
    return {};
  }
  if (entry.type == "ledger-key") {
    return ViewText(entry.status == CardEntryStatus::Unsigned ? "contacts.card_file.ledger_key_unsigned"
                                                              : "contacts.card_file.ledger_key",
                    {{"role", ViewText("card.role." + entry.role)}, {"fingerprint", entry.fingerprint}});
  }
  if (entry.type == "relay-host") {
    return ViewText("contacts.card_file.relay_host", {{"fingerprint", entry.fingerprint}});
  }
  if (entry.type == "ledger-account") {
    return ViewText("contacts.card_file.ledger_account",
                    {{"account", std::to_string(entry.account)}, {"network", entry.network_id}});
  }
  if (entry.type == "messaging") {
    return ViewText("contacts.card_file.messaging", {{"fingerprint", entry.fingerprint}});
  }
  return {};
}

} // namespace

bool LooksLikeCardFile(const std::string_view text) {
  const size_t first = text.find_first_not_of(" \t\r\n");
  return first != std::string_view::npos && text[first] == '{';
}

CardFileNote NoteOfCardFile(const std::string_view text, const int64_t now_ms) {
  CardFileNote note;
  const Roe<CardRead> read = ReadCardFileChecked(text, now_ms);
  if (!read) {
    note.title = ViewText("contacts.card_file.title");
    note.body = ViewText("contacts.card_file.unreadable");
    return note;
  }
  const CardView view = ViewOfCard(*read);
  std::vector<std::string> lines;
  for (const CardEntryView& entry : view.entries) {
    if (entry.status == CardEntryStatus::Dropped) {
      ++note.dropped;
    } else if (entry.status == CardEntryStatus::Skipped) {
      ++note.skipped;
    } else if (std::string line = EntryLine(entry); !line.empty()) {
      lines.push_back(std::move(line));
      ++note.shown;
    } else {
      ++note.skipped; // a type this app reads but does not word
    }
  }
  note.readable = true;
  note.title = view.name.empty() ? ViewText("contacts.card_file.title")
                                 : ViewText("contacts.card_file.keys_title", {{"name", view.name}});
  for (const std::string& line : lines) {
    note.body += line + "\n";
  }
  if (note.skipped > 0) {
    note.body += ViewText(note.skipped == 1 ? "contacts.card_file.skipped_one" : "contacts.card_file.skipped",
                          {{"count", std::to_string(note.skipped)}}) +
                 "\n";
  }
  if (note.dropped > 0) {
    note.body += ViewText(note.dropped == 1 ? "contacts.card_file.dropped_one" : "contacts.card_file.dropped",
                          {{"count", std::to_string(note.dropped)}}) +
                 "\n";
  }
  note.body += ViewText("contacts.card_file.keys_note");
  return note;
}

std::optional<CardView> ReadCardFileView(const std::string_view text, const int64_t now_ms) {
  const Roe<CardRead> read = ReadCardFileChecked(text, now_ms);
  if (!read) {
    return std::nullopt;
  }
  return ViewOfCard(*read);
}

std::optional<TranscriptCardFile> CardFileFace(const CardView& view, const CardFilePerson& person) {
  const auto shown = [](const CardEntryView& entry) {
    return entry.status != CardEntryStatus::Dropped && entry.status != CardEntryStatus::Skipped;
  };
  for (const CardEntryView& entry : view.entries) {
    if (entry.type == "messaging" && shown(entry)) {
      TranscriptCardFile face;
      face.kind = TranscriptCardFile::Kind::Account;
      // Name, photo and account all come from the entry drawn: its own account card's nickname, else the card's.
      const bool nicknamed = entry.verified_nickname && !entry.verified_nickname->empty();
      face.title = nicknamed ? *entry.verified_nickname : view.name;
      if (face.title.empty()) {
        face.title = ViewText("chat.file.card_file");
      }
      const bool checked = entry.status == CardEntryStatus::Verified && !entry.account_id.empty();
      std::string seed;
      if (checked) {
        seed = person.stable_id ? person.stable_id(entry.account_id) : entry.account_id;
        face.photo = person.photo ? person.photo(entry.account_id) : std::string();
      }
      const AvatarGlyph glyph = MakeAvatarGlyph(face.title, seed);
      face.letter = glyph.letter;
      face.tone = glyph.tone;
      return face;
    }
  }
  std::optional<TranscriptCardFile> face;
  for (const CardEntryView& entry : view.entries) {
    const bool key = entry.type == "ledger-key" || entry.type == "relay-host";
    if (!key || !shown(entry) || entry.fingerprint.empty()) {
      continue;
    }
    if (face) {
      ++face->more_keys;
      continue;
    }
    face.emplace();
    face->kind = TranscriptCardFile::Kind::KeysOnly;
    face->title = view.name.empty() ? ViewText("chat.file.card_file") : view.name;
    face->fingerprint = entry.fingerprint;
    face->role = entry.type == "ledger-key" ? ViewText("card.role." + entry.role) : ViewText("chat.card.relay_host");
  }
  return face;
}

} // namespace pp::dude::present
