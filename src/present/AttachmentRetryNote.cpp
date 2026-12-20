#include "present/AttachmentRetryNote.h"

#include "i18n/LocalizationService.h"
#include "present/types/Names.h"

namespace pp::dude::present {

RetryNote DecideRetryNote(const RetryFacts& facts) {
  if (!facts.retried || !facts.failed) {
    return RetryNote::None;
  }
  if (facts.device_offline) {
    return RetryNote::NoNetwork;
  }
  if (!facts.has_server_copy) {
    return RetryNote::SenderDirectOnly;
  }
  return RetryNote::Failed;
}

const char* RetryNoteKey(const RetryNote note) {
  switch (note) {
    case RetryNote::NoNetwork:
      return "chat.attachment.retry_no_network";
    case RetryNote::SenderDirectOnly:
      return "chat.attachment.retry_sender_direct";
    case RetryNote::Failed:
      return "chat.attachment.retry_failed";
    case RetryNote::None:
      break;
  }
  return nullptr;
}

const char* RetryNoteWord(const RetryNote note) {
  switch (note) {
    case RetryNote::NoNetwork:
      return "no-network";
    case RetryNote::SenderDirectOnly:
      return "sender-direct-only";
    case RetryNote::Failed:
      return "failed";
    case RetryNote::None:
      break;
  }
  return "none";
}

FileAskNote DecideFileAskNote(const TranscriptFileAsk& ask) {
  FileAskNote note{.offer_ask = ask.can_ask};
  if (ask.refusal) {
    switch (*ask.refusal) {
      case FileOfferResult::Gone:
        note.note_key = "chat.attachment.ask_gone";
        return note;
      case FileOfferResult::Busy:
        note.note_key = "chat.attachment.ask_busy";
        return note;
      case FileOfferResult::CannotPlace:
        note.note_key = "chat.attachment.ask_cannot_place";
        return note;
      case FileOfferResult::Node:
      case FileOfferResult::Url:
        break; // a place is no refusal
    }
  }
  if (ask.asked_at > 0) {
    note.note_key = "chat.attachment.ask_asked";
  }
  return note;
}

std::string FileAskErrorText(const int32_t error_code) {
  if (error_code == static_cast<int32_t>(FileAskBlocked::SenderCannotAnswer)) {
    return Tr("chat.attachment.ask_error.unavailable");
  }
  if (error_code == static_cast<int32_t>(FileAskBlocked::AskedToday)) {
    return Tr("chat.attachment.ask_error.today");
  }
  return Tr("chat.attachment.ask_error.other"); // not a received file, messaging not ready: nothing to act on
}

} // namespace pp::dude::present
