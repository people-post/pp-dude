#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string_view>
#include <ui/base/Types.h>
#include "view/types/Names.h"

namespace ui {
class SystemInterface;
}

namespace pp::dude::view {

/**
 * Where a paste read the clipboard: the system's change count then (it moves at every copy, by any app) and a hash of
 * the text read, so the text itself is kept nowhere but where it was pasted.
 */
struct PastedClipboardMark {
  long change_count = 0;
  std::size_t text_hash = 0;
};

/**
 * The mark of a paste that read `text`, with the change count asked just before and just after the read: none where the
 * system keeps no count, or when the two differ (a copy came between them, so the count does not say which text).
 */
std::optional<PastedClipboardMark> MarkPastedClipboard(std::optional<long> count_before, std::string_view text,
                                                       std::optional<long> count_after);

/** The clipboard's text as a paste read it, with its mark (MarkPastedClipboard). */
struct MarkedClipboardText {
  ui::String text;
  std::optional<PastedClipboardMark> mark;
};

/**
 * Reads the clipboard's text, asking `change_count` (ClipboardChangeCount) just before and just after, for every paste
 * of the recovery phrase's words that reads the clipboard itself (the Paste button, Cmd/Ctrl+V in a cell).
 */
MarkedClipboardText ReadClipboardMarked(ui::SystemInterface& system,
                                        const std::function<std::optional<long>()>& change_count);

/**
 * Empties the system clipboard when it still holds exactly `text`, the pasted words. Where the system keeps a change
 * count (`count_now`), the clipboard is never read (on iOS a read asks the person again): it is emptied only when
 * `mark` was made for `text` and the count has not moved since; else it is left as it is. Where there is no count, the
 * clipboard is read and compared. Never logged.
 */
void ClearClipboardIfStillPasted(ui::SystemInterface& system, const std::optional<PastedClipboardMark>& mark,
                                 std::optional<long> count_now, std::string_view text);

} // namespace pp::dude::view
