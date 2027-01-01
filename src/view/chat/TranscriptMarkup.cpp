#include "view/chat/TranscriptMarkup.h"

#include "view/ChatFormHelper.h"

#include "view/RmlEscape.h"

#include "view/ViewSystem.h"

#include "view/chat/EmojiOnlyScale.h"

#include "view/chat/TextFold.h"

#include <algorithm>

#include <cctype>

#include <cmath>

#include <sstream>
#include <string_view>

#include <utility>

namespace pp::dude::view {

/**
 * A click handler's string argument: backslash-escaped for the invoker's single-quoted literal,
 * then HTML-attribute-escaped — it sits in a double-quoted RML attribute
 * (data-event-click="fn('...')") the DOM parser decodes before the invoker sees it, so a raw '"'
 * would end the attribute whatever the JS-side escaping. Ids and emoji can come from a peer.
 */
std::string JsArgInAttribute(const std::string& value) {
  std::string out;
  out.reserve(value.size());
  for (const char ch : value) {
    switch (ch) {
      case '\\':
        out += "\\\\";
        break;
      case '\'':
        out += "\\'";
        break;
      case '"':
        out += "&quot;";
        break;
      case '<':
        out += "&lt;";
        break;
      case '>':
        out += "&gt;";
        break;
      case '&':
        out += "&amp;";
        break;
      default:
        out.push_back(ch);
        break;
    }
  }
  return out;
}

std::string SystemLineRml(const std::string& text, const std::vector<std::string>& lines_below) {
  std::string body = EscapeRml(text);
  for (const std::string& line : lines_below) {
    body += "<br/>" + EscapeRml(line); // only where the app puts a line
  }
  return "<div class=\"chat-system-line muted\"><p>" + body + "</p></div>";
}

std::string ChatActionButtonsRml(const std::vector<std::string>& labels) {
  std::ostringstream out;
  for (size_t i = 0; i < labels.size(); ++i) {
    out << "<button class=\"chat-suggestion\" data-event-click=\"send_chat_action('__ENTRY__', " << i << ")\">"
        << EscapeRml(labels[i]) << "</button>";
  }
  return out.str();
}

std::string AddChatActionButtons(const std::string& assistant_rml, const std::vector<std::string>& labels) {
  if (labels.empty() || assistant_rml.find("chat-suggestion") != std::string::npos ||
      assistant_rml.find("chat-working-set-chip") != std::string::npos) {
    return assistant_rml;
  }
  const std::string buttons = ChatActionButtonsRml(labels);
  constexpr const char* stack_close = "</div>";
  if (assistant_rml.size() > 6 && assistant_rml.find("<div class=\"stack\">") == 0 &&
      assistant_rml.compare(assistant_rml.size() - 6, 6, stack_close) == 0) {
    return assistant_rml.substr(0, assistant_rml.size() - 6) + buttons + stack_close;
  }
  return assistant_rml + buttons;
}

namespace {

std::string RouteSvgRml(const TranscriptRoute route) {
  switch (route) {
    case TranscriptRoute::Direct:
      return "<svg class=\"route-icon\" src=\"../icons/v2/route-direct.svg\" width=\"18\" height=\"12\"></svg>";
    case TranscriptRoute::Relay:
      return "<svg class=\"route-icon\" src=\"../icons/v2/route-relay.svg\" width=\"18\" height=\"12\"></svg>";
    case TranscriptRoute::None:
      break;
  }
  return {};
}

std::string HydrateChatActions(const std::string& body_rml, const std::vector<std::string>& labels) {
  if (labels.empty() || body_rml.find("chat-suggestion") != std::string::npos ||
      body_rml.find("chat-working-set-chip") != std::string::npos) {
    return body_rml;
  }
  return body_rml + ChatActionButtonsRml(labels);
}

/**
 * The photo icon in the middle of a placeholder (static: no animation, the page would redraw every frame). An <svg> and
 * no <div>: the clip's own end is found as the first "</div>" after its marks (PictureClipSpan, DropPictureImages).
 */
constexpr const char* kPicturePlaceholderIconRml =
    "<svg class=\"chat-picture-placeholder-icon\" src=\"../icons/v2/photo.svg\" width=\"28\" height=\"28\"></svg>";

/**
 * A picture fitted into its bubble: a clip box with the fitted size and rounded corners (the engine does not round an
 * <img>), the picture in it (a tall one cropped to its middle), then `overlay`. `src` empty: the box alone (a grey
 * placeholder by its class). `fit` unknown ({0, 0}): the stylesheet fills the box. `img_attrs` go on the <img>.
 */
std::string PictureClipRml(const PictureBubbleSize& fit, const std::string& src, const std::string& clip_class,
                           const std::string& img_attrs, const std::string& overlay = {},
                           const std::string& clip_attrs = {}) {
  std::string html = "<div class=\"chat-attachment-clip" + clip_class;
  if (fit.width_dp > 0) {
    html += "\" style=\"width:" + std::to_string(fit.width_dp) + "dp;height:" + std::to_string(fit.height_dp) + "dp\"";
  } else {
    html += " chat-attachment-clip--auto\""; // unknown size: the stylesheet fills the box
  }
  html += clip_attrs + ">";
  if (!src.empty()) {
    html += "<img class=\"chat-attachment-image\" src=\"" + EscapeRml(src) + "\"";
    if (fit.width_dp > 0) {
      html += " width=\"" + std::to_string(fit.width_dp) + "\" height=\"" + std::to_string(fit.image_height_dp) + "\"";
      if (fit.image_offset_dp > 0) {
        html +=
            " style=\"margin-top:-" + std::to_string(fit.image_offset_dp) + "dp\""; // a tall picture shows its middle
      }
    }
    html += img_attrs + "/>";
  }
  return html + overlay + "</div>";
}

} // namespace

std::string RouteRml(const TranscriptTime& time) {
  if (time.send_marked) {
    return {};
  }
  std::string rml = RouteSvgRml(time.route);
  if (!time.via_node.empty()) {
    rml += "<span class=\"route-via\">" + EscapeRml(time.via_node) + " · </span>";
  }
  return rml;
}

std::string AttachmentClockRml(const TranscriptTime& time, const char* css_class) {
  if (time.clock.empty()) {
    return {};
  }
  return std::string("<div class=\"") + css_class + "\">" + RouteRml(time) + EscapeRml(time.clock) + "</div>";
}

PictureBubbleSize FitPictureInBubble(const int width_px, const int height_px) {
  if (width_px <= 0 || height_px <= 0) {
    return {};
  }
  const double width_scale = static_cast<double>(kPictureBubbleMaxWidthDp) / width_px;
  double scale = std::min(1.0, width_scale);
  const int short_side = std::min(width_px, height_px);
  if (short_side * scale < kPictureBubbleMinShortSideDp) {
    // A small picture grows to a sane short side, but never past the box width.
    scale = std::min(width_scale, static_cast<double>(kPictureBubbleMinShortSideDp) / short_side);
  }
  PictureBubbleSize out;
  out.width_dp = std::max(1, static_cast<int>(std::lround(width_px * scale)));
  out.image_height_dp = std::max(1, static_cast<int>(std::lround(height_px * scale)));
  out.height_dp = std::min(out.image_height_dp, kPictureBubbleMaxHeightDp);
  out.image_offset_dp = (out.image_height_dp - out.height_dp) / 2;
  return out;
}

std::string PictureTapAttr(const std::string& message_id) {
  return " data-event-click=\"open_picture('" + JsArgInAttribute(message_id) + "')\"";
}

std::string ChatPictureClipRml(const std::string& message_id, const std::string& hash_hex,
                               const ChatPictureSource& picture) {
  // Its size is given, so the frame round it is laid out for that size and never for the file's own; the engine does
  // not round an <img>, so a clip box with the same size and rounded corners holds it. The clip names its message and
  // bytes, so a preview made later replaces only this clip (ReplacePictureClip).
  const PictureBubbleSize fit = FitPictureInBubble(picture.width_px, picture.height_px);
  const std::string tap = PictureTapAttr(message_id);
  const std::string marks = " pic-id=\"" + EscapeRml(message_id) + "\" pic-hash=\"" + EscapeRml(hash_hex) + "\"";
  if (picture.placeholder || picture.local_path.empty()) {
    return PictureClipRml(fit, std::string(), " chat-picture-placeholder", std::string(), kPicturePlaceholderIconRml,
                          marks + tap);
  }
  return PictureClipRml(fit, picture.local_path, std::string(), tap, std::string(), marks);
}

namespace {

/** Where the picture clip of `message_id` starts and ends ([begin, end)) in a row's RML; nullopt: none. */
std::optional<std::pair<size_t, size_t>> PictureClipSpan(const std::string& rml, const std::string& message_id) {
  const std::string mark = " pic-id=\"" + EscapeRml(message_id) + "\"";
  const size_t at = rml.find(mark);
  if (at == std::string::npos) {
    return std::nullopt;
  }
  const size_t begin = rml.rfind("<div class=\"chat-attachment-clip", at);
  // The clip holds an <img .../> or nothing: its own end is the first close after its marks.
  const size_t close = rml.find("</div>", at);
  if (begin == std::string::npos || close == std::string::npos) {
    return std::nullopt;
  }
  return std::make_pair(begin, close + 6);
}

} // namespace

bool ReplacePictureClip(std::string& rml, const std::string& message_id, const std::string& clip_rml) {
  const auto span = PictureClipSpan(rml, message_id);
  if (!span) {
    return false;
  }
  rml.replace(span->first, span->second - span->first, clip_rml);
  return true;
}

bool RowShowsPicturePlaceholder(const MessageDisplayRow& row, const std::string& hash_hex) {
  const std::string_view rml(row.content_rml.data(), row.content_rml.size());
  const std::string mark = "pic-hash=\"" + EscapeRml(hash_hex) + "\"";
  for (size_t at = rml.find(mark); at != std::string_view::npos; at = rml.find(mark, at + mark.size())) {
    const size_t begin = rml.rfind("<div class=\"chat-attachment-clip", at);
    const size_t open_end = rml.find('>', at);
    if (begin != std::string_view::npos && open_end != std::string_view::npos &&
        rml.substr(begin, open_end - begin).find("chat-picture-placeholder") != std::string_view::npos) {
      return true;
    }
  }
  return false;
}

bool DropPictureImages(std::string& rml) {
  bool changed = false;
  static const std::string kClip = "<div class=\"chat-attachment-clip";
  for (size_t begin = rml.find(kClip); begin != std::string::npos; begin = rml.find(kClip, begin + 1)) {
    const size_t open_end = rml.find('>', begin);
    if (open_end == std::string::npos) {
      break;
    }
    const std::string open_tag = rml.substr(begin, open_end - begin);
    if (open_tag.find(" pic-id=\"") == std::string::npos ||
        open_tag.find("chat-picture-placeholder") != std::string::npos) {
      continue; // not a chat picture's clip (the marks are only on those), or already its placeholder
    }
    const size_t close = rml.find("</div>", open_end);
    if (close == std::string::npos) {
      break;
    }
    rml.erase(open_end + 1, close - open_end - 1); // the <img .../> goes: nothing points at the wiped file
    rml.insert(open_end + 1, kPicturePlaceholderIconRml);
    rml.insert(begin + kClip.size(), " chat-picture-placeholder");
    changed = true;
  }
  // A video's poster and a sound file's cover come from the same view cache. The poster's <img> goes and its frame
  // stays empty (VideoBodyRml's frame without a poster); the cover becomes the music note it shows without one.
  // An attribute value never holds "/>" (EscapeText escapes '>'), so the first one after the tag closes it.
  const auto drop_tag = [&rml, &changed](const std::string& tag, const std::string& instead) {
    for (size_t at = rml.find(tag); at != std::string::npos; at = rml.find(tag, at + instead.size())) {
      const size_t end = rml.find("/>", at);
      if (end == std::string::npos) {
        return;
      }
      rml.replace(at, end + 2 - at, instead);
      changed = true;
    }
  };
  drop_tag("<img class=\"chat-attachment-video-poster\"", std::string());
  drop_tag("<img class=\"chat-audio-cover-image\"", kAudioCoverNoteRml);
  return changed;
}

namespace {

/** A video frame at least this wide (dp) has room for "size · time" in the row under it. */
constexpr int kVideoFooterWithSizeMinWidthDp = 150;

/**
 * The slim row under a picture's or video's media, inside the bubble (nothing is drawn over the media): at the right
 * "size · route icon time" (a picture has no size; `time_html` is the route icon and clock, empty for an unknown time or
 * on the card being sent). The row is always there, empty when it has nothing, so the card being sent is the size of
 * the card it turns into. The time part is phone-only (the desktop has the meta line), so its separator goes with it.
 * Whatever status a card would show on the left of the row goes in a `chat-foot-left` before the right part.
 */
std::string AttachmentFootRml(const std::string& size_text, const std::string& time_html) {
  std::string right;
  if (!size_text.empty()) {
    right = "<span class=\"chat-foot-size\">" + EscapeRml(size_text) + "</span>";
  }
  if (!time_html.empty()) {
    right += "<span class=\"chat-foot-time\">" + std::string(size_text.empty() ? "" : "\xC2\xA0\xC2\xB7\xE2\x80\x89") +
             time_html + "</span>";
  }
  return "<div class=\"chat-attachment-foot\">" +
         (right.empty() ? std::string() : "<span class=\"chat-foot-right\">" + right + "</span>") + "</div>";
}

/**
 * A video card's body, sent or being sent: the poster in its clip box (`poster_frame`: FitPictureInBubble; 216 x 122
 * when its size is unknown; the box empty when the poster file is gone), or the bare dark frame naming the file; `inner` over it (the play disc, or the
 * upload disc); under it the footer row with the size and the time (AttachmentFootRml). `frame_attrs` go on the frame
 * (the tap).
 */
std::string VideoBodyRml(const bool poster_frame, const std::string& poster_path, const int width, const int height,
                         const std::string& frame_attrs, const std::string& inner, const std::string& label,
                         const std::string& size_text, const std::string& time_html,
                         const std::string& poster_attrs = {}) {
  // A frame too narrow for "size · time" under it drops the size (the time is what stays), so the bubble keeps hugging
  // the frame.
  constexpr int kBareFrameWidthDp = 200;
  int frame_width = kBareFrameWidthDp;
  PictureBubbleSize fit;
  if (poster_frame) {
    fit = FitPictureInBubble(width, height);
    if (fit.width_dp <= 0) {
      fit = {216, 122, 122, 0};
    }
    frame_width = fit.width_dp;
  }
  const bool with_size = !size_text.empty() && (time_html.empty() || frame_width >= kVideoFooterWithSizeMinWidthDp);
  const std::string footer = AttachmentFootRml(with_size ? size_text : std::string(), time_html);
  std::string html = "<div class=\"chat-attachment-video\">";
  if (poster_frame) {
    html += "<div class=\"chat-attachment-clip chat-attachment-video-frame\" style=\"width:" +
            std::to_string(fit.width_dp) + "dp;height:" + std::to_string(fit.height_dp) + "dp\"" + frame_attrs + ">";
    if (!poster_path.empty()) {
      html += "<img class=\"chat-attachment-video-poster\" src=\"" + EscapeRml(poster_path) + "\" width=\"" +
              std::to_string(fit.width_dp) + "\" height=\"" +
              std::to_string(fit.image_height_dp > 0 ? fit.image_height_dp : fit.height_dp) + "\"" +
              (fit.image_offset_dp > 0 ? " style=\"margin-top:-" + std::to_string(fit.image_offset_dp) + "dp\"" : "") +
              poster_attrs + "/>";
    }
    html += inner;
    html += "</div>";
  } else {
    html += "<div class=\"chat-attachment-video-frame chat-attachment-video-frame--bare\"" + frame_attrs + ">";
    html += "<div class=\"chat-attachment-video-badge\">" + EscapeRml(ViewText("chat.card.video_badge")) + "</div>";
    html += "<p class=\"text chat-attachment-video-name\">" + EscapeRml(label) + "</p>";
    html += inner;
    html += "</div>";
  }
  return html + footer + "</div>";
}

/** The card file's type tile face: a card drawn, not letters. */
std::string CardFileTileFaceRml() {
  return "<svg class=\"chat-file-tile-icon\" src=\"../icons/v2/card-file.svg\" width=\"30\" height=\"30\"></svg>";
}

/**
 * The file type tile's face: a card file's card, else the name's extension in capitals (at most 4 letters), else the
 * generic file icon.
 */
std::string FileTileFaceRml(const std::string& name) {
  if (IsCardFileName(name)) {
    return CardFileTileFaceRml();
  }
  const std::string label = FileTypeTileLabel(name);
  if (label.empty()) {
    return "<svg class=\"chat-file-tile-icon\" src=\"../icons/v2/file.svg\" width=\"30\" height=\"30\"></svg>";
  }
  return "<span class=\"chat-file-tile-label\">" + EscapeRml(label) + "</span>";
}

/** The line under a file's name: its size, after "Card file" for a card file (the name alone does not say it). */
std::string FileSizeLine(const std::string& name, const std::string& size_text) {
  if (!IsCardFileName(name)) {
    return size_text;
  }
  const std::string kind = ViewText("chat.file.card_file");
  return size_text.empty() ? kind : kind + " · " + size_text;
}

/**
 * A file card, sent or being sent (one generator, so a bubble and the sent card it turns into have the same size): a
 * 72dp type tile on the left (`tile_inner` drawn over it: the upload disc), the name (two lines at most) and the size
 * line on the right, `after` last. `row_attrs` go on the row that fills the card (the sent card's tap opens the file),
 * not on the card: reaction chips hung on the card are its siblings, so a tap on one never opens the file.
 */
std::string FileCardRml(const std::string& name, const std::string& size_text, const std::string& row_attrs,
                        const std::string& tile_inner, const std::string& after) {
  return "<div class=\"chat-card chat-attachment-card chat-file-card\"><div class=\"chat-file-row\"" + row_attrs +
         "><div class=\"chat-file-tile\">" + FileTileFaceRml(name) + tile_inner +
         "</div><div class=\"chat-file-text\"><p class=\"chat-file-name\">" + EscapeRml(name) +
         "</p><p class=\"chat-file-size\">" + EscapeRml(FileSizeLine(name, size_text)) + "</p></div></div>" + after +
         "</div>";
}

/** The route icon and clock of an attachment bubble without their wrapper (a video's pill carries them after the size). */
std::string AttachmentClockParts(const TranscriptTime& time) {
  return time.clock.empty() ? std::string() : RouteRml(time) + EscapeRml(time.clock);
}

/** The time slot of a file card: always there (empty for an unknown time), so the card being sent, which has the slot
 *  but no time yet, is the size of the card it turns into. */
std::string FileCardClockRml(const TranscriptTime& time) {
  const std::string clock = AttachmentClockRml(time, "chat-attachment-clock");
  return clock.empty() ? std::string("<div class=\"chat-attachment-clock\"></div>") : clock;
}

/**
 * The ring of a download in progress or waiting, in the not-ready card in place of a text line: the upload ring's disc
 * and ring (the same classes), a tap cancels the download. A picture or video has its percent under the disc, a file
 * in the disc's middle (the upload's two looks). Waiting (percent < 0) and just started draw the same 0%. The outer
 * element's `dl-key` is what a progress report finds the ring by (DownloadRings); the ids carry both the message and
 * the attachment, so a file shown in two messages or two files in one never share an id.
 */
std::string DownloadRingRml(const std::string& message_id, const std::string& key, const int percent,
                            const bool percent_in_disc) {
  const std::string id = EscapeRml(message_id + "-" + key);
  const std::string text = PendingPercentText(std::max(percent, 0));
  const std::string core =
      percent_in_disc
          ? "<span id=\"" + id + "-dl-percent\" class=\"chat-file-percent\">" + text + "</span>"
          : "<svg class=\"chat-pending-icon\" src=\"../icons/v2/close.svg\" width=\"18\" height=\"18\"></svg>";
  std::string html =
      "<div class=\"chat-download-ring\" dl-key=\"" + EscapeRml(key) +
      "\"><button class=\"chat-pending-disc\" type=\"button\" title=\"" +
      EscapeRml(ViewText("chat.attachment.cancel_download")) + "\" data-event-click=\"cancel_attachment_download('" +
      JsArgInAttribute(message_id) + "')\"><div id=\"" + id +
      "-dl-ring\" class=\"chat-pending-ring\" style=\"decorator: " + PendingRingDecorator(std::max(percent, 0)) +
      "\"></div><div class=\"chat-pending-core\">" + core + "</div></button>";
  if (!percent_in_disc) {
    html += "<p id=\"" + id + "-dl-percent\" class=\"chat-pending-percent\">" + text + "</p>";
  }
  return html + "</div>";
}

/** The upload disc of item `upload`: the ring (the percent) and `core` in its middle; uploading: cancel, failed: retry. */
std::string PendingDiscRml(const PendingUploadCard& upload, const std::string& core) {
  const bool failed = upload.state == PendingUploadCard::State::Failed;
  const bool cancelling = upload.state == PendingUploadCard::State::Cancelling;
  std::string disc = "<button class=\"chat-pending-disc";
  if (cancelling) {
    disc += " chat-pending-disc--busy\" type=\"button\">";
  } else if (failed) {
    disc += "\" type=\"button\" title=\"" + EscapeRml(ViewText("chat.attachment.retry")) +
            "\" data-event-click=\"retry_attachment_send('" + JsArgInAttribute(upload.row_id) + "')\">";
  } else {
    disc += "\" type=\"button\" title=\"" + EscapeRml(ViewText("chat.attachment.cancel_send")) +
            "\" data-event-click=\"cancel_attachment_send('" + JsArgInAttribute(upload.row_id) + "')\">";
  }
  if (!failed) {
    disc += "<div id=\"" + PendingRingElementId(upload.row_id) + "\" class=\"chat-pending-ring";
    if (kPendingProgressRing && !cancelling) {
      disc += "\" style=\"decorator: " + PendingRingDecorator(upload.percent) + "\"></div>";
    } else {
      disc += " chat-pending-ring--spin\"></div>";
    }
  }
  return disc + "<div class=\"chat-pending-core\">" + core + "</div></button>";
}

/** The corner ✕ that gives a failed item up (a 44dp target). */
std::string PendingDiscardRml(const PendingUploadCard& upload, const char* extra_class) {
  return std::string("<button class=\"chat-pending-discard") + extra_class + "\" type=\"button\" title=\"" +
         EscapeRml(ViewText("common.cancel")) + "\" data-event-click=\"discard_attachment_send('" +
         JsArgInAttribute(upload.row_id) +
         "')\"><div class=\"chat-pending-discard-disc\">"
         "<svg class=\"chat-pending-icon\" src=\"../icons/v2/close.svg\" width=\"20\" height=\"20\"></svg>"
         "</div></button>";
}

std::string UnsupportedRml() {
  return "<div class=\"chat-card chat-unsupported-card\"><p class=\"text muted\">" +
         EscapeRml(ViewText("chat.card.unsupported")) + "</p></div>";
}

// A quote shows at most two lines: line breaks would waste them.
std::string OneLine(std::string text) {
  std::replace(text.begin(), text.end(), '\n', ' ');
  std::replace(text.begin(), text.end(), '\r', ' ');
  return text;
}

std::string CallRowRml(const TranscriptCallRow& row) {
  std::string html = "<div class=\"chat-call-row";
  if (!row.connected) {
    html += " muted";
  }
  if (row.tappable) {
    // Tap = call back, same type as the record, the way the header's call button starts one.
    html += " chat-call-row--tappable\" data-event-click=\"call_back('";
    html += row.video ? "1" : "0";
    html += "')";
  }
  html += "\"><svg class=\"chat-call-row-icon\" src=\"../icons/v2/" + row.icon + ".svg\"></svg>";
  html += "<span class=\"chat-call-row-text\">" + EscapeRml(row.text) + "</span>";
  // Only a call that connected shows how its record travelled (the record's own transport, which may differ from the
  // call's audio path). A group call's media always goes through the server, so it shows the relay icon.
  std::string route;
  if (row.connected) {
    route = RouteSvgRml(row.route);
  }
  html += route;
  if (!row.clock.empty()) {
    html += "<span class=\"chat-call-row-time\">" + row.clock + "</span>";
  }
  html += "</div>";
  return html;
}

/**
 * A message that asks the person to act (DESIGN § 5.4): one card for a group's, a node's and a payment's. Its kind is a
 * class (`chat-action-card--group|node|pay`); a node's or a payment's has a glyph before the heading and its status line
 * in its tone (`tone-*`), a group's keeps the look it had (no glyph, a muted line). `--ours` on a card we sent.
 */
std::string ActionCardRml(const TranscriptActionCard& card) {
  const char* kind = "group";
  const char* glyph = nullptr;
  switch (card.glyph) {
    case CardGlyph::Group:
      break;
    case CardGlyph::Node:
      kind = "node";
      glyph = "../icons/v2/server-fill.svg";
      break;
    case CardGlyph::Pay:
      kind = "pay";
      glyph = "../icons/v2/creditcard-fill.svg";
      break;
  }
  std::string html = std::string("<div class=\"chat-card chat-group-invite chat-action-card chat-action-card--") +
                     kind + (card.ours ? " chat-action-card--ours" : "") + "\">";
  if (glyph) {
    html += std::string("<div class=\"chat-action-card-head\"><svg class=\"chat-action-card-glyph\" src=\"") + glyph +
            "\" width=\"18\" height=\"18\"></svg><h3 class=\"heading-3\">" + EscapeRml(card.title) + "</h3></div>";
  } else {
    html += "<h3 class=\"heading-3\">" + EscapeRml(card.title) + "</h3>";
  }
  html += "<p class=\"text muted\">" + EscapeRml(card.body) + "</p>";
  if (card.status_line && !glyph) {
    html += "<p class=\"text muted\">" + EscapeRml(*card.status_line) + "</p>";
  } else if (card.status_line) {
    html += std::string("<p class=\"text chat-action-card-status tone-") + StatusToneWord(card.tone) + "\">" +
            EscapeRml(*card.status_line) + "</p>";
  }
  html += HydrateChatActions("", card.action_labels);
  html += "</div>";
  if (!card.action_labels.empty() && html.find("__ENTRY__") != std::string::npos) {
    return InjectEntryPlaceholders(html, JsArgInAttribute(card.message_id));
  }
  return html;
}

std::string DeletedRml(const TranscriptDeleted& deleted) {
  // On the sender's side, small and grey, so it is clear whose message it was.
  const std::string side = deleted.ours ? "bubble-user" : "bubble-assistant";
  return "<div class=\"bubble " + side + " bubble-deleted\"><p class=\"bubble-deleted-text\">" +
         EscapeRml(ViewText("chat.message.deleted")) + "</p></div>";
}

/**
 * A contact card in the transcript, a compact file-card look (same classes, so the sides, the width and the clock follow
 * the file card): a round avatar on the left (their photo when this device has one, else the initial on the colour the
 * contact list uses), the name in one line, "Contact card" under it. A tap opens the person's page; a card that cannot be
 * read has nothing to open. A card file holding an account wears the same look; `tap` goes on the row.
 */
std::string ContactCardFrameRml(const std::string& name, const std::string& photo, const std::string& letter,
                                const int tone, const std::string& tap, const TranscriptTime& time) {
  std::string avatar = "<div class=\"chat-contact-avatar avatar-tone-" + std::to_string(std::clamp(tone, 0, 7)) + "\">";
  if (!photo.empty()) {
    avatar += "<img class=\"avatar-photo chat-contact-avatar-photo\" src=\"" + EscapeRml(photo) + "\"/>";
  } else {
    avatar += "<p class=\"chat-contact-avatar-letter\">" + EscapeRml(letter) + "</p>";
  }
  avatar += "</div>";
  return "<div class=\"chat-card chat-attachment-card chat-file-card chat-contact-card\"><div class=\"chat-file-row "
         "chat-contact-row\"" +
         tap + ">" + avatar + "<div class=\"chat-file-text\"><p class=\"chat-file-name chat-contact-name\">" +
         EscapeRml(name) + "</p><p class=\"chat-file-size\">" + EscapeRml(ViewText("chat.card.contact_card")) +
         "</p></div></div>" + FileCardClockRml(time) + "</div>";
}

/** A contact card sent in the chat: tapping it opens the person's page. */
std::string ContactCardRml(const TranscriptContactCard& card) {
  const std::string tap = card.tappable
                              ? " data-event-click=\"open_contact_card('" + JsArgInAttribute(card.message_id) + "')\""
                              : std::string();
  return ContactCardFrameRml(card.name, card.photo, card.letter, card.tone, tap, card.time);
}

/**
 * A card file that was read: an account's as a contact card, keys only as the file card with the card tile, the holder
 * on one line, "Key card", the first key's fingerprint, then its role and how many more (each line one line, never
 * broken in the middle). A tap opens it either way.
 */
std::string CardFileRml(const TranscriptCardFile& card) {
  const std::string tap = " data-event-click=\"open_card_file('" + JsArgInAttribute(card.message_id) + "')\"";
  if (card.kind == TranscriptCardFile::Kind::Account) {
    return ContactCardFrameRml(card.title, card.photo, card.letter, card.tone, tap, card.time);
  }
  std::string role_line = card.role;
  if (card.more_keys > 0) {
    role_line +=
        (role_line.empty() ? "" : " · ") + ViewText("chat.card.more_keys", {{"count", std::to_string(card.more_keys)}});
  }
  std::string text = "<p class=\"chat-file-name chat-card-file-title\">" + EscapeRml(card.title) +
                     "</p><p class=\"chat-file-size\">" + EscapeRml(ViewText("chat.card.key_card")) + "</p>";
  for (const std::string* line : std::initializer_list<const std::string*>{&card.fingerprint, &role_line}) {
    if (!line->empty()) {
      text += "<p class=\"chat-file-size chat-card-file-key\">" + EscapeRml(*line) + "</p>";
    }
  }
  return "<div class=\"chat-card chat-attachment-card chat-file-card chat-card-file\"><div class=\"chat-file-row\"" +
         tap + "><div class=\"chat-file-tile\">" + CardFileTileFaceRml() + "</div><div class=\"chat-file-text\">" +
         text + "</div></div>" + FileCardClockRml(card.time) + "</div>";
}

std::string TxCardRml(const TranscriptTxCard& card) {
  std::string html =
      "<div class=\"chat-card chat-tx-card\"><h3 class=\"heading-3\">" + EscapeRml(card.summary) + "</h3>";
  if (card.has_fields) {
    html += "<p class=\"text muted\">" + EscapeRml(card.asset) + " · " + EscapeRml(card.amount) + " · " +
            EscapeRml(card.direction) + "</p>";
    if (!card.status_line.empty()) {
      html += "<p class=\"text muted\">" + EscapeRml(card.status_line) + "</p>";
    }
  }
  html += "</div>";
  return html;
}

std::string PictureCardRml(const TranscriptPictureCard& card) {
  // A tap opens the full picture in the app's picture viewer (projects/in-app-reader ir3; the system viewer until the
  // app binds the page). The bubble shows its preview (or the picture, when no longer than the preview) fitted inside
  // the box, or a placeholder of that size until the preview is made.
  std::string html = "<div class=\"chat-card chat-attachment-card chat-attachment-card--image\">";
  html += ChatPictureClipRml(card.message_id, card.hash_hex, card.picture);
  // The time is a row under the picture, inside the bubble, not over it; beside the clip, not in it (a preview that
  // arrives later replaces the clip alone, ReplacePictureClip).
  html += AttachmentFootRml({}, AttachmentClockParts(card.time));
  return html + "</div>";
}

std::string VideoCardRml(const TranscriptVideoCard& card) {
  // The whole frame is the tap target (the system player opens directly); the play disc is drawn over the poster
  // and takes no taps. The frame is clipped to the same size picture bubbles use, so nothing can exceed the bubble.
  const char* play_disc =
      "<div class=\"chat-attachment-video-play\"><svg class=\"chat-attachment-video-play-icon\" "
      "src=\"../icons/play.svg\" width=\"22\" height=\"22\"></svg></div>";
  std::string html = "<div class=\"chat-card chat-attachment-card chat-attachment-card--video\">";
  html += VideoBodyRml(!card.poster_path.empty(), card.poster_path, card.width_px, card.height_px,
                       " data-event-click=\"open_attachment('" + JsArgInAttribute(card.message_id) + "')\"", play_disc,
                       card.label, card.size_text, AttachmentClockParts(card.time));
  return html + "</div>";
}

std::string FileAttachmentRml(const TranscriptFileCard& card) {
  // The whole card opens the file: its type tile, name and size.
  return FileCardRml(card.label, card.size_text,
                     " data-event-click=\"open_attachment('" + JsArgInAttribute(card.message_id) + "')\"", {},
                     FileCardClockRml(card.time));
}

std::string WaitingCardRml(const TranscriptWaitingCard& card) {
  std::string html = "<div class=\"chat-card chat-attachment-card\">";
  html += "<h3 class=\"heading-3\">" + EscapeRml(card.label) + "</h3>";
  if (const std::string size_line = FileSizeLine(card.label, card.size_text); !size_line.empty()) {
    html += "<p class=\"text muted\">" + EscapeRml(size_line) + "</p>";
  }
  if (card.too_large) {
    html += "<p class=\"text muted\">" + ViewText("chat.attachment.too_large_receive") + "</p>";
  } else {
    // The ring, the Download button or the failed line with Retry: one element a tap redraws on its own.
    html += DownloadStateCardRml(card.message_id, card.fetch, card.download_key, card.download_percent,
                                 card.percent_in_disc, card.failed_note_key, card.offer_ask);
  }
  html += AttachmentClockRml(card.time, "chat-attachment-clock"); // a card still waiting for its file
  html += "</div>";
  return html;
}

// Escaped text with its https links tappable and its eligible mentions highlighted. A link's click carries the message
// id and the link's index; the handler finds the URL again in the stored text, so none sits in the markup. A mention's
// click carries its index among the message's mentions, so the handler finds the account again the same way.
std::string LinkedTextRml(const std::string& text, const std::string& id_arg,
                          const std::vector<TranscriptTextMark>& marks_in) {
  if (marks_in.empty() || id_arg.empty()) {
    return EscapeRml(text);
  }
  std::vector<TranscriptTextMark> marks = marks_in;
  std::sort(marks.begin(), marks.end(),
            [](const TranscriptTextMark& a, const TranscriptTextMark& b) { return a.begin < b.begin; });
  std::string out;
  size_t pos = 0;
  for (const TranscriptTextMark& mark : marks) {
    std::string open;
    switch (mark.kind) {
      case TranscriptTextMark::Kind::Link:
        open = "<span class=\"chat-link\" data-event-click=\"open_message_link('" + id_arg + "', " +
               std::to_string(mark.index) + ")\">";
        break;
      case TranscriptTextMark::Kind::Mention:
        open = "<span class=\"chat-mention\" data-event-click=\"open_mention('" + id_arg + "', " +
               std::to_string(mark.index) + ")\">";
        break;
      case TranscriptTextMark::Kind::Everyone:
        open = "<span class=\"chat-mention chat-mention--everyone\">";
        break;
    }
    out += EscapeRml(text.substr(pos, mark.begin - pos));
    out += open + EscapeRml(mark.shown) + "</span>";
    pos = mark.end;
  }
  out += EscapeRml(text.substr(pos));
  return out;
}

std::string TextBubbleRml(const TranscriptTextBubble& bubble) {
  const std::string bubble_class = bubble.ours ? "bubble-user" : "bubble-assistant";
  const std::string paragraph = bubble.ours ? "<p class=\"bubble-text\">" : "<p class=\"bubble-text-peer\">";
  std::string badges;
  if (bubble.shared_badge) {
    badges = "<div class=\"chat-message-meta\"><span class=\"chat-shared-badge muted\">" +
             ViewText("chat.shared_badge") + "</span></div>";
  }
  // A long text folds: its start (with the links and mentions that end before the cut, their indexes kept), "…", and a
  // button that shows it whole; shown whole, the button folds it again.
  const std::optional<size_t> cut =
      bubble.folds && !bubble.id_arg.empty() ? TextFoldCut(bubble.text, bubble.marks) : std::nullopt;
  std::string words;
  if (cut && !bubble.expanded) {
    std::vector<TranscriptTextMark> kept;
    for (const TranscriptTextMark& mark : bubble.marks) {
      if (mark.end <= *cut) {
        kept.push_back(mark);
      }
    }
    words = LinkedTextRml(bubble.text.substr(0, *cut), bubble.id_arg, kept) + "\xE2\x80\xA6"; // …
  } else {
    words = LinkedTextRml(bubble.text, bubble.id_arg, bubble.marks);
  }
  // A reply that quotes a message: the quote as a block on top (no "> " markers shown), the reply under it.
  std::string text_rml;
  if (bubble.quote) {
    text_rml = "<div class=\"chat-quote chat-quote--jump\" data-event-click=\"jump_to_quote('" + bubble.id_arg +
               "')\"><p class=\"chat-quote-text\">" + EscapeRml(OneLine(*bubble.quote)) + "</p></div>" + paragraph +
               words + "</p>";
  } else {
    text_rml = paragraph + words + "</p>";
  }
  if (cut) {
    text_rml += "<button class=\"bubble-fold\" type=\"button\" data-event-click=\"toggle_fold('" + bubble.id_arg +
                "')\">" + ViewText(bubble.expanded ? "chat.fold.less" : "chat.fold.more") + "</button>";
  }
  // The time sits at the bottom right inside the bubble (phones; hidden on the desktop, which has the meta line). An
  // edited message says so before it, in the same size and colour.
  if (!bubble.clock.empty()) {
    text_rml += "<div class=\"bubble-time\">" + RouteRml(bubble.time) + bubble.clock + "</div>";
  }
  // Only emoji (no quote, 1-6 of them): drawn large without a bubble (EmojiOnlyScale).
  std::string emoji_class;
  if (!bubble.quote) {
    const EmojiScale scale = EmojiOnlyScale(bubble.text);
    if (scale != EmojiScale::None) {
      emoji_class = scale == EmojiScale::ExtraLarge ? " bubble-emoji bubble-emoji--xl" : " bubble-emoji";
    }
  }
  std::string body =
      badges + "<div class=\"bubble " + bubble_class + emoji_class + "\" selectable=\"text\">" + text_rml + "</div>";
  body = HydrateChatActions(body, bubble.action_labels);
  // __ENTRY__ is only ever introduced by HydrateChatActions' own template above; never treat a literal "__ENTRY__"
  // typed into the text (peer-controlled) as a placeholder to fill in.
  if (!bubble.action_labels.empty() && body.find("__ENTRY__") != std::string::npos) {
    return InjectEntryPlaceholders(body, JsArgInAttribute(bubble.message_id));
  }
  return body;
}

// A line of reaction chips hung on a bubble, in dp: six chips without counts, which fits beside a bubble on a 360dp
// screen. A chip's share, as components.rcss draws one: a pill with a 2dp ring and 7dp padding on each side around an
// 18dp emoji (about 41dp), and for a count of more than one a 3dp margin and about 8dp a 14dp digit.
constexpr int kReactionLineDp = 246;
constexpr int kReactionChipDp = 41;
constexpr int kReactionCountMarginDp = 3;
constexpr int kReactionDigitDp = 8;

int ReactionChipDp(const TranscriptReactionChip& chip) {
  if (chip.count <= 1) {
    return kReactionChipDp;
  }
  return kReactionChipDp + kReactionCountMarginDp +
         kReactionDigitDp * static_cast<int>(std::to_string(chip.count).size());
}

// The index of each line's first chip: a line takes chips while they fit in kReactionLineDp (one chip at least).
std::vector<size_t> ReactionLineStarts(const std::vector<TranscriptReactionChip>& chips) {
  std::vector<size_t> starts;
  int used = 0;
  for (size_t i = 0; i < chips.size(); ++i) {
    const int width = ReactionChipDp(chips[i]);
    if (starts.empty() || used + width > kReactionLineDp) {
      starts.push_back(i);
      used = 0;
    }
    used += width;
  }
  return starts;
}

// Reaction chips. `overlay`: the row sits inside the bubble / card, drawn as small pills over its bottom edge
// (position: absolute, so the row's height is the bubble's and avatar, tail and bubble bottom line up), in lines
// (ReactionLineStarts) going down from there. Otherwise (no bubble or card to hang it on) it follows the content as a
// line of its own, which marks where the body ends, and wraps at its width. Each chip is a button whose pill is drawn
// smaller inside it.
std::string ReactionsRml(const std::string& target_id, const std::vector<TranscriptReactionChip>& reactions,
                         const bool overlay) {
  std::ostringstream rml;
  // menu-anchor-end: the message menu opens right under the bubble, over this row (ContextMenuHost).
  rml << (overlay ? "<div class=\"chat-reaction-row chat-reaction-row--overlay\">"
                  : "<div class=\"chat-reaction-row\" menu-anchor-end=\"\">");
  const std::vector<size_t> line_starts = overlay ? ReactionLineStarts(reactions) : std::vector<size_t>();
  size_t next_line = 0;
  for (size_t i = 0; i < reactions.size(); ++i) {
    const TranscriptReactionChip& chip = reactions[i];
    if (next_line < line_starts.size() && line_starts[next_line] == i) {
      rml << (i == 0 ? "" : "</div>") << "<div class=\"chat-reaction-line\">";
      ++next_line;
    }
    rml << "<button class=\"chat-reaction-chip";
    if (chip.mine) {
      rml << " chat-reaction-chip--mine";
    }
    rml << "\" type=\"button\" data-event-click=\"open_reactors('" << JsArgInAttribute(target_id)
        << "')\"><span class=\"chat-reaction-pill\">" << EscapeRml(chip.emoji);
    if (chip.count > 1) {
      rml << "<span class=\"chat-reaction-count\">" << chip.count << "</span>";
    }
    rml << "</span></button>";
  }
  rml << (overlay && !reactions.empty() ? "</div></div>" : "</div>");
  return rml.str();
}

// Puts the reaction row inside the first bubble or card of `content` (marked chat-reaction-host, the row's
// positioning box); false when there is none, and `content` is unchanged.
bool AddReactionsToHost(std::string& content, const std::string& target_id,
                        const std::vector<TranscriptReactionChip>& reactions) {
  size_t at = std::string::npos;
  for (const char* opener : {"<div class=\"bubble ", "<div class=\"chat-card"}) {
    const size_t found = content.find(opener);
    if (found != std::string::npos && found < at) {
      at = found;
    }
  }
  const size_t tag_end = at == std::string::npos ? at : content.find('>', at);
  if (tag_end == std::string::npos) {
    return false;
  }
  content.insert(tag_end + 1, ReactionsRml(target_id, reactions, true));
  content.insert(content.find('"', at + std::string("<div class=\"").size()), " chat-reaction-host");
  return true;
}

} // namespace

std::string DownloadStateCardInnerRml(const std::string& message_id, const AttachmentFetch fetch,
                                      const std::string& key, const int percent, const bool percent_in_disc,
                                      const std::string& failed_note_key, const bool offer_ask) {
  if (fetch == AttachmentFetch::Downloading) {
    return DownloadRingRml(message_id, key, percent, percent_in_disc);
  }
  if (fetch == AttachmentFetch::Pending) {
    return "<button class=\"chat-suggestion\" type=\"button\" data-event-click=\"download_attachment('" +
           JsArgInAttribute(message_id) + "')\">" + ViewText("chat.attachment.download") + "</button>";
  }
  std::string rml = "<p class=\"text muted\">" +
                    ViewText(failed_note_key.empty() ? "chat.attachment.download_failed" : failed_note_key) +
                    "</p><button class=\"chat-suggestion\" type=\"button\" data-event-click=\"retry_attachment('" +
                    JsArgInAttribute(message_id) + "')\">" + ViewText("chat.attachment.retry") + "</button>";
  if (offer_ask) {
    // Beside Retry, the same pill a little quieter: Retry tries again, this asks the sender to send it again.
    rml +=
        "<button class=\"chat-suggestion chat-suggestion-secondary\" type=\"button\" "
        "data-event-click=\"ask_for_file('" +
        JsArgInAttribute(message_id) + "')\">" + ViewText("chat.attachment.ask") + "</button>";
  }
  return rml;
}

std::string DownloadStateCardRml(const std::string& message_id, const AttachmentFetch fetch, const std::string& key,
                                 const int percent, const bool percent_in_disc, const std::string& failed_note_key,
                                 const bool offer_ask) {
  return "<div class=\"chat-download-state\" dl-card=\"" + EscapeRml(key) + "\" dl-msg=\"" + EscapeRml(message_id) +
         "\" dl-disc=\"" + (percent_in_disc ? "1" : "0") + "\">" +
         DownloadStateCardInnerRml(message_id, fetch, key, percent, percent_in_disc, failed_note_key, offer_ask) +
         "</div>";
}

std::string PendingRingDecorator(int percent) {
  percent = std::clamp(percent, 0, 100);
  if (percent == 0) {
    return "none";
  }
  if (percent == 100) {
    return "conic-gradient(white 0%, white 100%)";
  }
  const std::string at = std::to_string(percent) + "%";
  return "conic-gradient(white 0%, white " + at + ", transparent " + at + ")";
}

std::string PendingRingElementId(const std::string& row_id) {
  return row_id + "-ring";
}

std::string PendingPercentElementId(const std::string& row_id) {
  return row_id + "-percent";
}

std::string PendingThumbElementId(const std::string& row_id) {
  return row_id + "-thumb";
}

bool DropPendingThumbImage(std::string& rml, const std::string& row_id) {
  // PictureClipRml writes no <img> without a thumbnail: the clip alone is the placeholder.
  const size_t id_at = rml.find("id=\"" + PendingThumbElementId(row_id) + "\"");
  const size_t start = id_at == std::string::npos ? id_at : rml.rfind("<img ", id_at);
  const size_t end = start == std::string::npos ? start : rml.find("/>", id_at);
  if (end == std::string::npos) {
    return false;
  }
  rml.erase(start, end + 2 - start);
  return true;
}

std::string PendingPercentText(const int percent) {
  return std::to_string(std::clamp(percent, 0, 100)) + "%";
}

std::string PendingPictureCardRml(const PendingUploadCard& upload) {
  const bool failed = upload.state == PendingUploadCard::State::Failed;
  const bool cancelling = upload.state == PendingUploadCard::State::Cancelling;
  // The disc: the whole 48dp is the target (uploading: cancel; failed: retry; cancelling: nothing to tap).
  std::string core;
  if (failed) {
    core = "<svg class=\"chat-pending-icon\" src=\"../icons/v2/retry.svg\" width=\"20\" height=\"20\"></svg>";
  } else if (!cancelling) {
    core = "<svg class=\"chat-pending-icon\" src=\"../icons/v2/close.svg\" width=\"18\" height=\"18\"></svg>";
  }
  std::string overlay = "<div class=\"chat-pending-center\">" + PendingDiscRml(upload, core);
  if (!failed) {
    overlay += "<p id=\"" + PendingPercentElementId(upload.row_id) + "\" class=\"chat-pending-percent\">" +
               PendingPercentText(upload.percent) + "</p>";
  }
  overlay += "</div>";
  if (failed) {
    overlay += PendingDiscardRml(upload, "");
  }
  if (upload.kind == PendingUploadCard::Kind::Video) {
    // The sent video's card and frame (VideoBodyRml): the poster, or the bare frame when there is none; no play key
    // while it uploads. Built once the poster is known, so its size never changes.
    return "<div class=\"chat-card chat-attachment-card chat-attachment-card--video chat-pending-video\">" +
           VideoBodyRml(upload.size_known, upload.thumb_path, upload.width_px, upload.height_px, "", overlay,
                        upload.title, upload.size_text.empty() ? std::string("…") : upload.size_text, {},
                        " id=\"" + PendingThumbElementId(upload.row_id) + "\"") +
           "</div>";
  }
  const PictureBubbleSize fit = FitPictureInBubble(upload.width_px, upload.height_px);
  return "<div class=\"chat-card chat-attachment-card chat-attachment-card--image chat-pending-picture\">" +
         PictureClipRml(fit, upload.thumb_path, " chat-pending-picture-clip",
                        " id=\"" + PendingThumbElementId(upload.row_id) + "\"", overlay) +
         AttachmentFootRml({}, {}) + "</div>";
}

std::string PendingFileCardRml(const PendingUploadCard& upload) {
  const bool failed = upload.state == PendingUploadCard::State::Failed;
  // The percent sits in the disc's middle (no cross: the disc itself is the cancel target).
  const std::string core =
      failed ? "<svg class=\"chat-pending-icon\" src=\"../icons/v2/retry.svg\" width=\"20\" height=\"20\"></svg>"
             : "<span id=\"" + PendingPercentElementId(upload.row_id) + "\" class=\"chat-file-percent\">" +
                   PendingPercentText(upload.percent) + "</span>";
  std::string tile_inner = "<div class=\"chat-pending-center\">" + PendingDiscRml(upload, core) + "</div>";
  if (failed) {
    tile_inner += PendingDiscardRml(upload, " chat-file-discard");
  }
  return FileCardRml(upload.title, upload.size_text.empty() ? std::string("…") : upload.size_text, "", tile_inner,
                     "<div class=\"chat-attachment-clock\"></div>");
}

std::string PendingVoiceOverlayRml(const PendingUploadCard& upload) {
  const bool failed = upload.state == PendingUploadCard::State::Failed;
  // The disc over the play button: uploading cancels, failed retries, cancelling only spins. The percent is in its middle.
  const std::string core =
      failed ? "<svg class=\"chat-pending-icon\" src=\"../icons/v2/retry.svg\" width=\"16\" height=\"16\"></svg>"
      : upload.state == PendingUploadCard::State::Cancelling
          ? std::string()
          : "<span id=\"" + PendingPercentElementId(upload.row_id) + "\" class=\"chat-file-percent\">" +
                PendingPercentText(upload.percent) + "</span>";
  std::string overlay = "<div class=\"chat-voice-pending\">" + PendingDiscRml(upload, core) + "</div>";
  if (failed) {
    overlay += PendingDiscardRml(upload, " chat-voice-discard");
  }
  return overlay;
}

bool IsCardFileName(const std::string& name) {
  static constexpr std::string_view kExtension = ".ppcard";
  if (name.size() <= kExtension.size()) {
    return false;
  }
  const std::string_view tail = std::string_view(name).substr(name.size() - kExtension.size());
  for (size_t i = 0; i < kExtension.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(tail[i])) != kExtension[i]) {
      return false;
    }
  }
  return true;
}

std::string FileTypeTileLabel(const std::string& name) {
  const size_t dot = name.rfind('.');
  if (dot == std::string::npos || dot == 0 || dot + 1 >= name.size()) {
    return {};
  }
  std::string ext = name.substr(dot + 1);
  if (ext.size() > 4) {
    return {};
  }
  for (char& ch : ext) {
    if (!std::isalnum(static_cast<unsigned char>(ch))) {
      return {};
    }
    ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
  }
  return ext;
}

std::string FileTypeTileKind(const std::string& label) {
  static const std::pair<const char*, const char*> kKinds[] = {
      {"TXT", "txt"},  {"MD", "txt"},  {"LOG", "txt"}, {"RTF", "txt"},  {"PDF", "pdf"}, {"ZIP", "zip"}, {"RAR", "zip"},
      {"7Z", "zip"},   {"TAR", "zip"}, {"GZ", "zip"},  {"TGZ", "zip"},  {"BZ2", "zip"}, {"XZ", "zip"},  {"DOC", "doc"},
      {"DOCX", "doc"}, {"ODT", "doc"}, {"XLS", "xls"}, {"XLSX", "xls"}, {"CSV", "xls"}, {"ODS", "xls"},
  };
  for (const auto& entry : kKinds) {
    if (label == entry.first) {
      return entry.second;
    }
  }
  return "other";
}

std::string TranscriptBodyRml(const TranscriptBody& body) {
  struct Draw {
    std::string operator()(const TranscriptPrebuilt& b) const { return b.rml; }
    std::string operator()(const TranscriptSystemLine& b) const { return SystemLineRml(b.text, b.lines_below); }
    std::string operator()(const TranscriptCallRow& b) const { return CallRowRml(b); }
    std::string operator()(const TranscriptActionCard& b) const { return ActionCardRml(b); }
    std::string operator()(const TranscriptDeleted& b) const { return DeletedRml(b); }
    std::string operator()(const TranscriptUnsupported&) const { return UnsupportedRml(); }
    std::string operator()(const TranscriptContactCard& b) const { return ContactCardRml(b); }
    std::string operator()(const TranscriptTxCard& b) const { return TxCardRml(b); }
    std::string operator()(const TranscriptPictureCard& b) const { return PictureCardRml(b); }
    std::string operator()(const TranscriptVideoCard& b) const { return VideoCardRml(b); }
    std::string operator()(const TranscriptFileCard& b) const { return FileAttachmentRml(b); }
    std::string operator()(const TranscriptCardFile& b) const { return CardFileRml(b); }
    std::string operator()(const TranscriptWaitingCard& b) const { return WaitingCardRml(b); }
    std::string operator()(const TranscriptTextBubble& b) const { return TextBubbleRml(b); }
  };
  return std::visit(Draw{}, body);
}

bool TranscriptBodyIsDeleted(const std::string& content_rml) {
  return content_rml.find("bubble-deleted") != std::string::npos;
}

size_t ReactionLineCount(const std::vector<TranscriptReactionChip>& chips) {
  return ReactionLineStarts(chips).size();
}

size_t DressTranscriptRow(std::string& content, const TranscriptRowDress& dress) {
  if (dress.asked_question) {
    content = "<div class=\"chat-quote chat-quote--asked\"><p class=\"chat-quote-text\">" +
              EscapeRml(OneLine(*dress.asked_question)) + "</p></div>" + content;
  }
  size_t hung_lines = 0;
  if (!dress.reactions.empty()) {
    if (AddReactionsToHost(content, dress.message_id, dress.reactions)) {
      hung_lines = ReactionLineCount(dress.reactions);
    } else {
      content += ReactionsRml(dress.message_id, dress.reactions, false);
    }
  }
  for (const std::string& badge : dress.badges) {
    content +=
        "<span class=\"chat-annotation-badge\" title=\"" + EscapeRml(badge) + "\">" + EscapeRml(badge) + "</span>";
  }
  return hung_lines;
}

std::string OrphanAnnotationRml(const std::string& text) {
  return "<div class=\"chat-orphan-annotation muted\"><span class=\"chat-annotation-badge\">" + EscapeRml(text) +
         "</span> <span class=\"text-xs\">" + EscapeRml(ViewText("chat.annotation.unlinked")) + "</span></div>";
}

bool AddGroupSenderName(std::string& content, const std::string& message_id, const std::string& name, const int tone) {
  // The name goes at the top of the bubble; rows without a bubble (cards, calls) keep it as a line above.
  static const std::string kBubbleOpen = "<div class=\"bubble bubble-assistant";
  const size_t bubble_at = content.find(kBubbleOpen);
  const size_t bubble_end = bubble_at == std::string::npos ? bubble_at : content.find('>', bubble_at);
  if (bubble_end == std::string::npos) {
    return false;
  }
  // A tap on the name opens the member's page (ChatController::OpenGroupSender).
  content.insert(bubble_end + 1, "<div class=\"chat-group-name chat-group-name--" + std::to_string(tone) +
                                     "\" data-event-click=\"open_sender('" + JsArgInAttribute(message_id) + "')\">" +
                                     EscapeRml(name) + "</div>");
  return true;
}

void AddOnlyYouMark(std::string& content) {
  content = "<div class=\"chat-message-meta\"><span class=\"chat-shared-badge chat-only-you-badge muted\">" +
            EscapeRml(ViewText("chat.only_you_badge")) + "</span></div>" + content;
}

// #210: our message's send mark, just left of its bubble or card (inline before it, so the row's right alignment keeps
// it beside the bubble's bottom). A clock while the send is under way (not tappable); the red mark when it did not go
// out, a 44dp button whose tap says why (show_send_failure). Nothing for None.
void AddSendMark(std::string& content, const TranscriptSendMark mark, const std::string& message_id) {
  if (mark == TranscriptSendMark::None) {
    return;
  }
  std::string rml;
  if (mark == TranscriptSendMark::Queued) {
    rml = "<div class=\"send-mark send-mark--queued\" title=\"" + EscapeRml(ViewText("chat.send.mark.queued")) +
          "\"><svg class=\"send-mark-icon\" src=\"../icons/v2/clock.svg\" width=\"16\" height=\"16\"></svg></div>";
  } else {
    rml = "<button class=\"send-mark send-mark--failed\" type=\"button\" title=\"" +
          EscapeRml(ViewText("chat.send.mark.failed")) + "\" data-event-click=\"show_send_failure('" +
          JsArgInAttribute(message_id) +
          "')\"><svg class=\"send-mark-icon\" src=\"../icons/v2/alert-circle.svg\" width=\"20\" "
          "height=\"20\"></svg></button>";
  }
  size_t at = std::string::npos;
  for (const char* opener : {"<div class=\"bubble ", "<div class=\"chat-card"}) {
    const size_t found = content.find(opener);
    if (found != std::string::npos && found < at) {
      at = found;
    }
  }
  content.insert(at == std::string::npos ? 0 : at, rml);
}

// The last bubble of a run gets a speech-bubble tail: a small element at the bubble's bottom corner (received: left,
// sent: right) plus classes that square that corner. Bubbles without a background (deleted) get none.
bool AddBubbleTail(std::string& content, bool ours) {
  size_t at = std::string::npos;
  for (const char* opener : {"<div class=\"bubble ", "<div class=\"chat-card chat-attachment-card",
                             "<div class=\"chat-card chat-voice-card"}) {
    const size_t found = content.find(opener);
    if (found != std::string::npos && found < at) {
      at = found;
    }
  }
  const size_t tag_end = at == std::string::npos ? at : content.find('>', at);
  if (tag_end == std::string::npos || content.substr(at, tag_end - at).find("bubble-deleted") != std::string::npos) {
    return false;
  }
  const char* host = ours ? " bubble-tail-host bubble-tail-host--out" : " bubble-tail-host bubble-tail-host--in";
  const char* tail = ours ? "<svg class=\"bubble-tail bubble-tail-out\" src=\"../icons/v2/bubble-tail-right.svg\" "
                            "width=\"16\" height=\"20\"></svg>"
                          : "<svg class=\"bubble-tail bubble-tail-in\" src=\"../icons/v2/bubble-tail-left.svg\" "
                            "width=\"16\" height=\"20\"></svg>";
  content.insert(tag_end + 1, tail);
  content.insert(content.find('"', at + std::string("<div class=\"").size()), host);
  return true;
}

} // namespace pp::dude::view
