#include "present/AttachmentRetryNote.h"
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

} // namespace pp::dude::present
