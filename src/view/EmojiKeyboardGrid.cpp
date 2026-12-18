#include "view/EmojiKeyboardGrid.h"

#include <algorithm>

namespace pp::dude::view {

EmojiKeyboardGrid::EmojiKeyboardGrid(const std::vector<EmojiCategory>& categories) {
  glyphs_.reserve(categories.size());
  first_column_.reserve(categories.size());
  for (const EmojiCategory& category : categories) {
    const size_t index = glyphs_.size();
    first_column_.push_back(columns_.size());
    for (size_t g = 0; g < category.glyphs.size(); g += kRows) {
      columns_.push_back({index, g});
    }
    glyphs_.push_back(category.glyphs);
  }
}

size_t EmojiKeyboardGrid::FirstColumn(const size_t category) const {
  return category < first_column_.size() ? first_column_[category] : columns_.size();
}

size_t EmojiKeyboardGrid::CategoryOf(const size_t column) const {
  if (columns_.empty()) {
    return 0;
  }
  return columns_[std::min(column, columns_.size() - 1)].category;
}

const std::string* EmojiKeyboardGrid::At(const size_t column, const size_t row) const {
  if (column >= columns_.size() || row >= kRows) {
    return nullptr;
  }
  const ColumnRef& ref = columns_[column];
  const std::vector<std::string>& glyphs = glyphs_[ref.category];
  const size_t index = ref.first_glyph + row;
  return index < glyphs.size() ? &glyphs[index] : nullptr;
}

} // namespace pp::dude::view
