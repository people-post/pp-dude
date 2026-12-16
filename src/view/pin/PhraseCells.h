#pragma once

#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "view/types/Names.h"

namespace pp::dude::view {

inline constexpr int kPhraseCellCount = 24;

/**
 * The 24 cells of the recovery-phrase entry page: what each holds, which are marked red, and how typing, a separator,
 * a paste and Continue move between them. Pure (no UI, no log): the page binds the result, the core still decodes and
 * checks the phrase. The words are secrets: nothing here is ever logged.
 */
class PhraseCells {
public:
  /** What an edit asks the page to do next: focus a cell (-1: leave the focus where it is). */
  struct Result {
    int focus = -1;
  };

  /** What Continue found. */
  struct Check {
    bool ok = false;
    /** The first cell to look at (0-based) when not ok. */
    int first_problem = -1;
    /** The first problem is an empty cell (else a word that is not on the list). */
    bool first_is_empty = false;
  };

  /**
   * Cell `index` now holds `raw` (what the field says after a keystroke or an input method's burst). Letters go lower
   * case. Space (half or full width), comma (half or full width) and line breaks end a word: one word with such a
   * separator after it fills the cell and moves on; two or more words (a paste, a swipe-typed run) fill this cell and the
   * ones after it, one word each, and words beyond the last cell are dropped.
   */
  Result OnInput(int index, std::string_view raw);

  /** Enter: ends a filled cell like a separator does. */
  Result OnEnter(int index);

  /**
   * The Backspace key went down in cell `index`. The key's listener runs before the field's own deletion and its task is
   * queued before the field's change (FIFO), so this runs while the model still holds the cell as it was before the key:
   * only when that was empty does the focus go to the cell before it.
   */
  Result OnBackspaceKey(int index);

  /** Focus left cell `index`: marks it red when it holds a word that is not on the list. */
  void OnBlur(int index);

  /**
   * A paste (the Paste button, Cmd/Ctrl+V, a long-press paste): the clipboard's words fill from cell `first` (0-based)
   * onward, one word each, the rest dropped. Cells before `first` and after the last word written keep what they hold.
   */
  Result Paste(std::string_view clipboard, int first = 0);

  /** `text` holds two or more words (what the field would take as a paste, not as one word typed). */
  static bool HasSeveralWords(std::string_view text);

  /** Continue: marks every empty cell and every word not on the list red; true when all 24 are list words. */
  Check Validate();

  /** The 24 words, lower case, one space between: for the core. Empty unless every cell holds a word. */
  std::string Phrase() const;

  /** Every cell empty and unmarked. */
  void Clear();

  const std::string& Text(int index) const { return text_[static_cast<size_t>(index)]; }
  bool IsBad(int index) const { return bad_[static_cast<size_t>(index)]; }
  bool AnyText() const;

private:
  /** Words of `raw` (separators dropped, lower case) and whether a separator follows the last one. */
  static std::pair<std::vector<std::string>, bool> Split(std::string_view raw);
  Result Fill(int first, const std::vector<std::string>& words);
  void Mark(int index);

  std::array<std::string, kPhraseCellCount> text_{};
  std::array<bool, kPhraseCellCount> bad_{};
};

} // namespace pp::dude::view
