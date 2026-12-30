#pragma once

#include "view/chat/TranscriptMarkup.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace pp::dude::view {

/**
 * A long text message folds: the list shows its start and "Show more", so one message cannot fill the screen. Length is
 * counted in drawn columns, not bytes (a CJK character or an emoji takes two), a line break ends a line, and a line
 * wraps every kFoldLineColumns columns: a rough line count that does not depend on the window.
 */
inline constexpr size_t kFoldLineColumns = 60;
/** More lines than this fold. */
inline constexpr size_t kFoldOverLines = 12;
/** A folded message keeps about this many lines. */
inline constexpr size_t kFoldKeepLines = 8;

/**
 * Where a long message's text is cut when folded: a byte offset into `text`, or none when it is not long. The cut sits
 * on a whole character as a reader sees it (never inside a UTF-8 sequence, an emoji sequence or a letter with its
 * marks), never inside a link or mention of `marks`, and at a word end when there is one near it (text without spaces,
 * such as Chinese, is cut at a character). The text before the cut ends without trailing spaces. The view draws the
 * text before the cut; the presenter asks the same function whether a search hit lies past it.
 */
std::optional<size_t> TextFoldCut(const std::string& text, const std::vector<TranscriptTextMark>& marks);

} // namespace pp::dude::view
