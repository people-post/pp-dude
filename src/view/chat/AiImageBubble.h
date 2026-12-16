#pragma once

#include "view/chat/TranscriptMarkup.h"

#include <string>

namespace pp::dude::view {

inline constexpr int kAiPictureFrameDp = 3;

/**
 * Rewrites the bubble of a stored image question ("<marker><question>", the marker being `marker`).
 * `image_src` non-empty: the bubble becomes a picture bubble like a chat's (B181, FitPictureInBubble): the picture
 * fitted inside 200 x 240dp (`width` x `height` are its pixels), in a clip box with rounded corners (the engine does
 * not round an <img>), the question under it; the bubble is exactly as wide as the picture plus its 3dp frame, so the
 * question wraps inside it and nothing sticks out. Empty (no stored image, or the profile is locked): the marker is
 * shown as `marker_label`. `message_id` non-empty: a tap on the picture is open_picture(message_id). Anything else is returned as is.
 */
inline std::string DecorateAiImageBubbleRml(std::string rml, const std::string& marker, const std::string& image_src,
                                            const int width, const int height, const std::string& marker_label,
                                            const std::string& message_id = {}) {
  const std::string anchor = std::string("<p class=\"bubble-text\">") + marker;
  const size_t at = rml.find(anchor);
  if (at == std::string::npos) {
    return rml;
  }
  const std::string head = "<p class=\"bubble-text\">";
  if (image_src.empty()) {
    rml.replace(at, anchor.size(), head + marker_label + " ");
    return rml;
  }
  const PictureBubbleSize fit = FitPictureInBubble(width, height);
  // Unknown size (an older record): the chat's own fallback, a full-width box capped at the same height (--auto).
  const std::string size = fit.width_dp > 0 ? " style=\"width: " + std::to_string(fit.width_dp) +
                                                  "dp; height: " + std::to_string(fit.height_dp) + "dp;\""
                                            : std::string();
  const std::string clip_class =
      fit.width_dp > 0 ? "chat-ai-image-clip" : "chat-ai-image-clip chat-ai-image-clip--auto";
  const std::string img_size =
      fit.width_dp > 0
          ? " width=\"" + std::to_string(fit.width_dp) + "\" height=\"" + std::to_string(fit.image_height_dp) + "\"" +
                (fit.image_offset_dp > 0 ? " style=\"margin-top: -" + std::to_string(fit.image_offset_dp) + "dp;\""
                                         : "")
          : std::string();
  // A tap opens the big view: the chat picture's own event, handled for an AI question by ChatController::OpenPicture.
  const std::string tap = message_id.empty() ? std::string() : PictureTapAttr(message_id);
  rml.replace(at, anchor.size(),
              "<div class=\"" + clip_class + "\"" + size + tap + "><img class=\"chat-ai-image\" src=\"" + image_src +
                  "\"" + img_size + "/></div>" + head);
  // The user bubble (its class may carry more names, e.g. the tail's host): a picture bubble, as wide as the picture.
  const std::string bubble = "<div class=\"bubble bubble-user";
  const size_t open = rml.rfind(bubble, at);
  if (open == std::string::npos) {
    return rml;
  }
  const size_t class_end = rml.find('"', open + std::string("<div class=\"").size());
  if (class_end == std::string::npos || class_end > at) {
    return rml;
  }
  std::string extra = " bubble-user--picture\"";
  const int box_width = fit.width_dp > 0 ? fit.width_dp : kPictureBubbleMaxWidthDp;
  extra += " style=\"width: " + std::to_string(box_width + 2 * kAiPictureFrameDp) + "dp;\"";
  rml.replace(class_end, 1, extra);
  return rml;
}

} // namespace pp::dude::view
