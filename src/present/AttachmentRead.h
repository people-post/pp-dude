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

/** What a read makes of an attachment: a document page (ir1) or the picture viewer (ir3). */
enum class AttachmentReadKind { Document, Picture };

/** A picture's pixels for the viewer: the decoded copy, and the original's size. */
struct ReadPicturePixels {
  int width = 0;
  int height = 0;
  int full_width = 0;
  int full_height = 0;
  /** Premultiplied RGBA, width * height * 4 bytes. */
  std::vector<uint8_t> rgba;
};

/** The decoder's answer for a picture's bytes (platform DecodePictureBytes behind the port). */
struct PictureDecodeAnswer {
  std::optional<ReadPicturePixels> pixels;
  /** No pixels because the picture has more than kPictureMaxPixels (else: not a picture this build decodes). */
  bool too_large = false;
};

/** A received picture read for the in-app viewer (projects/in-app-reader ir3). */
struct ReadPicture {
  std::string title;
  /** None when `note_key` says why (too large, not a format this build decodes). Shared: the view keeps it. */
  std::shared_ptr<const ReadPicturePixels> pixels;
  std::string note_key;
  DocumentSource source;
};

/** The largest picture file the viewer reads (IR006), checked before it is decrypted, as a document's limit is. */
inline constexpr uint64_t kPictureReadLimitBytes = 64ull * 1024 * 1024;
/** The most pixels a picture may have to be decoded (refused from its header before decoding when it says). */
inline constexpr int64_t kPictureMaxPixels = 64'000'000;
/** The viewer's copy is at most this long on its long side: past any screen at a few times zoom, and a texture size
 *  every GPU the app runs on takes. */
inline constexpr int kPictureViewerMaxEdge = 4096;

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
  /** Worker: decodes a picture's plaintext (`type_hint`: its extension, for the decoder), scaled and premultiplied. */
  std::function<PictureDecodeAnswer(const ByteVector& bytes, const std::string& type_hint)> decode_picture;
  /** UI: shows a read document on a page of its own (DocumentPages::OpenRead). */
  std::function<void(ReadDocument document)> show;
  /** UI: shows a read picture in the viewer. */
  std::function<void(ReadPicture picture)> show_picture;
  /** UI: the bottom pill for `message_id`'s failure (nothing opens). */
  std::function<void(const std::string& message_id, const std::string& text)> fail;
};

/**
 * A chat's attachment read in the app (projects/in-app-reader): text, Markdown and PDF open on a document page (ir1),
 * a picture in the viewer (ir3, decoded on the worker the same way: the size first, the pixels only back).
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

  /** Reads `message_id`'s attachment as `kind`; false (nothing happens) while that one is being read already. */
  bool Begin(const std::string& thread_id, const std::string& message_id,
             AttachmentReadKind kind = AttachmentReadKind::Document);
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

/** What a read comes to: a page or a picture to show, or a pill (`fail_key`, a view text key) and nothing opens. */
struct AttachmentReadResult {
  std::optional<ReadDocument> document;
  std::optional<ReadPicture> picture;
  std::string fail_key;
};

/**
 * The worker's part, plain (AttachmentReadFlow runs it): what a read of `facts` comes to, its stored copy being
 * `stored_bytes` large. `plaintext` is asked only for a file this device holds and within its format's limit.
 */
AttachmentReadResult ReadAttachmentDocument(const AttachmentReadFacts& facts, uint64_t stored_bytes,
                                            const std::function<Roe<ByteVector>()>& plaintext);

/**
 * The same for a picture: the size checked before `plaintext` is asked (kPictureReadLimitBytes), then `decode`; the
 * plaintext is dropped before this returns. Too large or not decodable: the viewer opens with a note (and "Open in
 * another app").
 */
AttachmentReadResult ReadAttachmentPicture(
    const AttachmentReadFacts& facts, uint64_t stored_bytes, const std::function<Roe<ByteVector>()>& plaintext,
    const std::function<PictureDecodeAnswer(const ByteVector& bytes, const std::string& type_hint)>& decode);

} // namespace pp::dude::present
