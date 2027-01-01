#include "view/shell/PastedWordsClipboard.h"

#include <ui/base/SystemInterface.h>

#include <functional>
#include <string>
#include "view/types/Names.h"

namespace pp::dude::view {

namespace {

std::size_t HashOf(const std::string_view text) {
  return std::hash<std::string_view>{}(text);
}

} // namespace

std::optional<PastedClipboardMark> MarkPastedClipboard(const std::optional<long> count_before,
                                                       const std::string_view text,
                                                       const std::optional<long> count_after) {
  if (!count_before || !count_after || *count_before != *count_after) {
    return std::nullopt;
  }
  return PastedClipboardMark{*count_after, HashOf(text)};
}

void ClearClipboardIfStillPasted(ui::SystemInterface& system, const std::optional<PastedClipboardMark>& mark,
                                 const std::optional<long> count_now, const std::string_view text) {
  if (text.empty()) {
    return;
  }
  if (count_now) {
    if (mark && mark->change_count == *count_now && mark->text_hash == HashOf(text)) {
      system.SetClipboardText("");
    }
    return;
  }
  ui::String now;
  system.GetClipboardText(now);
  if (std::string_view(now.c_str(), now.size()) == text) {
    system.SetClipboardText("");
  }
}

} // namespace pp::dude::view
