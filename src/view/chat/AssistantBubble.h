#pragma once

#include "view/RmlEscape.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace pp::dude::view {

/**
 * The opening of an assistant's answer bubble (selectable text), with its `lang` for shaping when known
 * (DetectChatMessageLanguage).
 */
inline std::string AssistantBubbleOpen(const std::optional<std::string>& lang) {
  std::string open = "<div class=\"bubble bubble-assistant\"";
  if (lang) {
    open += " lang=\"" + *lang + "\"";
  }
  return open + " selectable=\"text\">";
}

/** An assistant's answer bubble round `body_rml` (AssistantBubbleOpen). */
inline std::string AssistantBubbleRml(const std::optional<std::string>& lang, const std::string& body_rml) {
  return AssistantBubbleOpen(lang) + body_rml + "</div>";
}

/** An assistant's bubble that says its answer could not be read: `text` as one error line. */
inline std::string AssistantErrorRml(const std::optional<std::string>& lang, const std::string& text) {
  return AssistantBubbleRml(lang, "<p class=\"error\">" + EscapeRml(text) + "</p>");
}

/**
 * Adds `added_class` to the span of each chat link of class `link_class` (`<span class="chat-link <link_class>"`, as
 * an answer's Markdown writes it) whose click index (open_chat_link('…', N)) `mark(N)` says.
 */
template <typename Mark>
std::string MarkChatLinks(std::string rml, const std::string_view link_class, const std::string_view added_class,
                          const Mark& mark) {
  const std::string open = "<span class=\"chat-link " + std::string(link_class) + "\"";
  const std::string click = " data-event-click=\"open_chat_link('";
  size_t at = 0;
  while ((at = rml.find(open, at)) != std::string::npos) {
    const size_t args = at + open.size();
    if (rml.compare(args, click.size(), click) != 0) {
      at = args;
      continue;
    }
    const size_t comma = rml.find("', ", args + click.size());
    const size_t close = comma == std::string::npos ? comma : rml.find(')', comma);
    if (close == std::string::npos) {
      break;
    }
    const std::string digits = rml.substr(comma + 3, close - comma - 3);
    bool number = !digits.empty() && digits.size() < 9;
    for (const char c : digits) {
      number = number && c >= '0' && c <= '9';
    }
    if (number && mark(static_cast<size_t>(std::stoul(digits)))) {
      rml.insert(args - 1, " " + std::string(added_class));
    }
    at = close;
  }
  return rml;
}

} // namespace pp::dude::view
