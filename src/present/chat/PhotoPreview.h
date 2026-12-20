#pragma once

#include "delivery/types/MessagingLimits.h"
#include "view/shell/PhotoPreviewRml.h"

#include <cstdint>
#include <string>
#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

/** The "Opening..." toast is only for a non-picture above the direct size (decrypting it takes a moment). */
inline bool OpenShowsOpeningToast(const bool picture_preview, const uint64_t byte_length) {
  return !picture_preview && byte_length > kMaxDirectAttachmentBytes;
}

/**
 * Which picture preview is up. Begin: a tap (true: mount it). Finish: the open's result arrived, success or
 * failure (true: it was up for this message, clear it).
 */
class PhotoPreviewTracker {
public:
  bool Begin(std::string message_id) {
    message_id_ = std::move(message_id);
    return !message_id_.empty();
  }
  bool Finish(const std::string& message_id) {
    if (message_id_.empty() || message_id_ != message_id) {
      return false;
    }
    message_id_.clear();
    return true;
  }
  bool Up() const { return !message_id_.empty(); }
  /** Whatever is up goes (the lock); true when one was. */
  bool Clear() {
    const bool was_up = Up();
    message_id_.clear();
    return was_up;
  }

private:
  std::string message_id_;
};

} // namespace pp::dude::present
