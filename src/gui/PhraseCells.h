#pragma once

#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pbr {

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
   * The Backspace key went down in cell `index`. The field has already deleted its character by the time the key event
   * is seen (and told OnInput), so "the cell was empty" is what it was before that edit: only then the focus goes to
   * the cell before it.
   */
  Result OnBackspaceKey(int index);

  /** Focus left cell `index`: marks it red when it holds a word that is not on the list. */
  void OnBlur(int index);

  /** The Paste button: the clipboard's words fill from the first cell. */
  Result Paste(std::string_view clipboard);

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
  /** Per cell: the last edit left it so (OnInput), and whether the cell was empty before that edit. */
  std::array<bool, kPhraseCellCount> edited_since_key_{};
  std::array<bool, kPhraseCellCount> empty_before_edit_{};
};

} // namespace pbr
