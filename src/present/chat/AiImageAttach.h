#pragma once

#include "ai/hub/AgentSession.h"
#include "messaging/types/AiImageRef.h"
#include "platform/AiImagePrep.h"
#include "view/chat/AiImageBubble.h"

#include <string>
#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

/** Inputs of the composer's attach-icon rule. */
struct AttachButtonInput {
  bool peer_thread_attach = false; // the peer-chat rule (call actions on, not an AI thread)
  bool ai_composer = false;        // an AI thread, or the home composer (its first send opens one)
  bool brief_preset = false;       // only the brief stream carries an image
  bool ai_usable = false;          // messaging ready and a brief key available
};

/** Peer threads keep their own rule. An AI composer shows the key whenever the preset can take an image at all
 *  (brief), whether or not the AI is reachable right now: a key that appears late or vanishes read as a bug (Kenneth
 *  2026-11-09); when the AI is not ready, the tap says so instead. */
inline bool ShowAttachButton(const AttachButtonInput& in) {
  return in.ai_composer ? in.brief_preset : in.peer_thread_attach;
}

/** Locale key for a failed PrepareAiImageFromFile; the cause decides the wording, never a generic hint. */
inline const char* AiImagePrepErrorKey(const AiImagePrepError error) {
  switch (error) {
    case AiImagePrepError::NotAnImage:
      return "chat.image.not_supported";
    case AiImagePrepError::TooLarge:
      return "chat.image.too_large";
    case AiImagePrepError::Failed:
      break;
  }
  return "chat.image.read_failed";
}

/** Locale key for AgentEvent::error_kind of an image turn; nullptr when the server's own wording stays. */
inline const char* AiImageErrorKindKey(const std::string& error_kind) {
  if (error_kind == "image_too_large") {
    return "chat.image.too_large";
  }
  if (error_kind == "image_unsupported") {
    return "chat.image.not_supported";
  }
  return nullptr;
}

/** The picture bubble's frame round the picture (`.bubble-user--picture` padding, components.rcss). */
/** DecorateAiImageBubbleRml for an AI question's marker (kAiImageTurnMarker). */
inline std::string DecorateAiImageBubble(std::string rml, const std::string& image_src, const int width,
                                         const int height, const std::string& marker_label,
                                         const std::string& message_id = {}) {
  return DecorateAiImageBubbleRml(std::move(rml), kAiImageTurnMarker, image_src, width, height, marker_label,
                                  message_id);
}

} // namespace pp::dude::present
