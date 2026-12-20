#include "present/AttachmentRead.h"

#include "present/document/DocumentBytes.h"
#include "view/ViewSystem.h"

#include <set>
#include <utility>

namespace pp::dude::present {

std::string ReadTitleOf(const std::string& sender_filename) {
  const size_t slash = sender_filename.find_last_of("/\\");
  std::string title = sender_filename.substr(slash == std::string::npos ? 0 : slash + 1);
  return title.empty() ? std::string("attachment") : title;
}

AttachmentReadResult ReadAttachmentDocument(const AttachmentReadFacts& facts, const uint64_t stored_bytes,
                                            const std::function<Roe<ByteVector>()>& plaintext) {
  AttachmentReadResult result;
  if (stored_bytes == 0) {
    result.fail_key = "chat.attachment.not_ready"; // not downloaded, or cleaned away
    return result;
  }
  const std::string title = ReadTitleOf(facts.filename);
  const auto page_saying = [&title](const char* note_key) {
    ReadDocument page;
    page.title = title;
    page.note_key = note_key;
    return page;
  };
  const std::optional<DocumentFormat> format = ReadableDocumentFormat(facts.mime, facts.filename);
  if (!format) {
    result.document = page_saying(kDocumentUnreadableNote);
    return result;
  }
  // IR006: before anything is decrypted, from what the sender declared and what this device holds.
  if (OverDocumentReadLimit(*format, facts.declared_bytes, stored_bytes)) {
    result.document = page_saying(kDocumentTooLargeNote);
    return result;
  }
  Roe<ByteVector> plain = plaintext ? plaintext() : Roe<ByteVector>(Error("no plaintext port"));
  if (!plain) {
    result.fail_key = "chat.attachment.open_failed"; // stored but not readable now (damaged, the profile locked)
    return result;
  }
  // The real size decides too: the declared one is the sender's word.
  if (plain->size() > DocumentReadLimit(*format)) {
    result.document = page_saying(kDocumentTooLargeNote);
    return result;
  }
  std::string bytes(plain->begin(), plain->end());
  plain->clear();
  plain->shrink_to_fit();
  std::optional<std::string> text = DocumentTextOf(*format, std::move(bytes));
  if (!text) {
    result.document = page_saying(kDocumentUnreadableNote); // IR004: the bytes are not what the name says
    return result;
  }
  result.document = ReadDocumentOf(title, *format, *text);
  return result;
}

struct AttachmentReadFlow::Core {
  AttachmentReadPorts ports;
  /** Messages being read now: a second tap waits for the first. */
  std::set<std::string> reading;
  /** Bumped by Forget: a read begun before it shows nothing. */
  uint64_t generation = 0;
};

AttachmentReadFlow::AttachmentReadFlow(AttachmentReadPorts ports) : core_(std::make_shared<Core>()) {
  core_->ports = std::move(ports);
}

bool AttachmentReadFlow::Reading(const std::string& message_id) const {
  return core_->reading.count(message_id) != 0;
}

void AttachmentReadFlow::Forget() {
  ++core_->generation;
  core_->reading.clear();
}

bool AttachmentReadFlow::Begin(const std::string& thread_id, const std::string& message_id) {
  const AttachmentReadPorts& ports = core_->ports;
  if (!ports.post_worker || !ports.post_ui || !ports.facts || message_id.empty() ||
      !core_->reading.insert(message_id).second) {
    return false;
  }
  const std::weak_ptr<Core> weak = core_;
  const uint64_t generation = core_->generation;
  // The ports are copied for the worker: the flow may be gone by the time it runs.
  ports.post_worker([weak, ports, generation, thread_id, message_id]() {
    AttachmentReadResult result;
    if (const std::optional<AttachmentReadFacts> facts = ports.facts(thread_id, message_id)) {
      const uint64_t stored = ports.stored_bytes ? ports.stored_bytes(facts->content_hash) : 0;
      result = ReadAttachmentDocument(*facts, stored, [&ports, &facts]() {
        return ports.plaintext ? ports.plaintext(facts->content_hash) : Roe<ByteVector>(Error("no plaintext port"));
      });
    } else {
      result.fail_key = "chat.attachment.not_ready";
    }
    if (result.document) {
      result.document->source = DocumentSource{thread_id, message_id};
    }
    ports.post_ui([weak, generation, message_id, result = std::move(result)]() mutable {
      const std::shared_ptr<Core> core = weak.lock();
      if (!core || core->generation != generation) {
        return; // the flow is gone, or the lock came first: nothing read shows
      }
      core->reading.erase(message_id);
      if (result.document) {
        if (core->ports.show) {
          core->ports.show(std::move(*result.document));
        }
      } else if (core->ports.fail) {
        core->ports.fail(ViewText(result.fail_key));
      }
    });
  });
  return true;
}

} // namespace pp::dude::present
