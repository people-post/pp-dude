#pragma once

#include "view/EmojiCatalog.h"

#include <cstddef>
#include <string>
#include <vector>

namespace pp::dude::view {

/**
 * The emoji keyboard's grid as numbers: the categories one after another in columns of kRows emoji, top to bottom (a
 * category's last column may be shorter), kColumnDp wide. Everything about it follows from column counts, so nothing
 * is measured on the page: where a category starts, which one is in view, which emoji a tap is on.
 */
class EmojiKeyboardGrid {
public:
  /** Four rows, as on the iPhone (Hongwei 2026-12-17). */
  static constexpr size_t kRows = 4;
  /** A little over seven columns across a 390dp phone, as the iPhone's (Hongwei 2026-12-17; 46dp showed 8.5). */
  static constexpr float kColumnDp = 52.f;

  EmojiKeyboardGrid() = default;
  explicit EmojiKeyboardGrid(const std::vector<EmojiCategory>& categories);

  size_t ColumnCount() const { return columns_.size(); }
  size_t CategoryCount() const { return first_column_.size(); }
  /** The first column of category `category` (ColumnCount() past the last). */
  size_t FirstColumn(size_t category) const;
  /** The category column `column` belongs to (the last one for a column past the end; 0 when there is none). */
  size_t CategoryOf(size_t column) const;
  /** The emoji at `column`, `row`; nullptr for an empty place. */
  const std::string* At(size_t column, size_t row) const;

private:
  struct ColumnRef {
    size_t category = 0;
    size_t first_glyph = 0;
  };
  std::vector<std::vector<std::string>> glyphs_; // per category
  std::vector<ColumnRef> columns_;
  std::vector<size_t> first_column_; // per category
};

} // namespace pp::dude::view
