#pragma once

#include "common/Error.h"
#include "core/crypto/CryptoTypes.h"
#include "present/document/DocumentBlocks.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/** A message's attachment as its sender declared it: what a read decides with before anything is decrypted. */
struct AttachmentReadFacts {
  std::string mime;
  std::string filename;
  uint64_t declared_bytes = 0;
  std::vector<uint8_t> content_hash;
};

/** What reading an attachment in the app needs (projects/in-app-reader). */
struct AttachmentReadPorts {
  std::function<void(std::function<void()>)> post_ui;
  std::function<void(std::function<void()>)> post_worker;
  /** Worker: the message's attachment (none: no such message, or not an attachment). */
  std::function<std::optional<AttachmentReadFacts>(const std::string& thread_id, const std::string& message_id)> facts;
  /** Worker: the size of this device's stored copy (encrypted); 0 when it has none. A stat: nothing is read. */
  std::function<uint64_t(const std::vector<uint8_t>& content_hash)> stored_bytes;
  /** Worker: the plaintext, decrypted into memory; fails when not stored, unreadable, or the profile is locked. */
  std::function<Roe<ByteVector>(const std::vector<uint8_t>& content_hash)> plaintext;
  /** UI: shows a read document on a page of its own (DocumentPages::OpenRead). */
  std::function<void(ReadDocument document)> show;
  /** UI: the bottom pill for a failure. */
  std::function<void(const std::string& text)> fail;
};

/**
 * A chat's attachment read in the app (projects/in-app-reader ir1): text, Markdown and PDF open on a document page.
 * On a worker: the size is checked first, from the declared size and the stored copy's (IR006), so a file over the
 * limit is never decrypted, and its page says it is too large; then the plaintext is read into memory, checked against
 * its type (IR004) and read into blocks there, once; the bytes go no further (IR003). Back on the UI thread the page
 * opens, unless Forget came first (the lock, a sign-out, a profile switch: IR008). A file that is not here (not
 * downloaded, cleaned away) or cannot be decrypted says so in the pill; one that does not agree with its type opens
 * a page that says it cannot be shown. Every page offers "Open in another app" (IR002).
 *
 * UI thread. The callbacks it hands out hold only a weak reference to its state: when the flow (the chat screen's
 * member) is destroyed first, a late one does nothing.
 */
class AttachmentReadFlow {
public:
  explicit AttachmentReadFlow(AttachmentReadPorts ports);

  /** Reads `message_id`'s attachment; false (nothing happens) while that one is being read already. */
  bool Begin(const std::string& thread_id, const std::string& message_id);
  /** Reads under way show nothing when they come back (the lock, a sign-out, a profile switch). */
  void Forget();
  /** A read of `message_id` is under way. */
  bool Reading(const std::string& message_id) const;

private:
  struct Core;
  std::shared_ptr<Core> core_;
};

/** The sender's file name as a page's title: its last part (no folders), else "attachment". */
std::string ReadTitleOf(const std::string& sender_filename);

/** What a read comes to: a page to show, or a pill (`fail_key`, a view text key) and no page. */
struct AttachmentReadResult {
  std::optional<ReadDocument> document;
  std::string fail_key;
};

/**
 * The worker's part, plain (AttachmentReadFlow runs it): what a read of `facts` comes to, its stored copy being
 * `stored_bytes` large. `plaintext` is asked only for a file this device holds and within its format's limit.
 */
AttachmentReadResult ReadAttachmentDocument(const AttachmentReadFacts& facts, uint64_t stored_bytes,
                                            const std::function<Roe<ByteVector>()>& plaintext);

} // namespace pp::dude::present
