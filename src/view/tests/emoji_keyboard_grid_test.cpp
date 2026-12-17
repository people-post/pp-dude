// The emoji keyboard's grid as numbers (INPUT.md § Emoji): the categories one after another in columns of four, a
// category's last column shorter, and every place found by counting columns.
#include "view/EmojiKeyboardGrid.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace pp::dude::view {
namespace {

EmojiCategory Category(const std::string& id, const int count) {
  EmojiCategory category{id, id, "", {}};
  for (int i = 0; i < count; ++i) {
    category.glyphs.push_back(id + std::to_string(i));
  }
  return category;
}

TEST(EmojiKeyboardGridTest, CategoriesRunOnInColumnsOfFour) {
  const EmojiKeyboardGrid grid({Category("a", 1), Category("b", 9), Category("c", 4)});
  ASSERT_EQ(grid.CategoryCount(), 3u);
  EXPECT_EQ(grid.ColumnCount(), 1u + 3u + 1u);
  EXPECT_EQ(grid.FirstColumn(0), 0u);
  EXPECT_EQ(grid.FirstColumn(1), 1u);
  EXPECT_EQ(grid.FirstColumn(2), 4u);
  EXPECT_EQ(grid.FirstColumn(3), grid.ColumnCount()) << "past the last";

  EXPECT_EQ(*grid.At(0, 0), "a0");
  EXPECT_EQ(grid.At(0, 1), nullptr) << "a column of one";
  EXPECT_EQ(*grid.At(1, 0), "b0");
  EXPECT_EQ(*grid.At(1, 3), "b3");
  EXPECT_EQ(*grid.At(2, 0), "b4") << "down, then the next column";
  EXPECT_EQ(*grid.At(3, 0), "b8");
  EXPECT_EQ(grid.At(3, 1), nullptr) << "the category's last, shorter column";
  EXPECT_EQ(*grid.At(4, 3), "c3");
  EXPECT_EQ(grid.At(5, 0), nullptr);
  EXPECT_EQ(grid.At(0, 4), nullptr) << "four rows";
}

TEST(EmojiKeyboardGridTest, AColumnKnowsItsCategory) {
  const EmojiKeyboardGrid grid({Category("a", 1), Category("b", 9), Category("c", 4)});
  EXPECT_EQ(grid.CategoryOf(0), 0u);
  EXPECT_EQ(grid.CategoryOf(1), 1u);
  EXPECT_EQ(grid.CategoryOf(3), 1u);
  EXPECT_EQ(grid.CategoryOf(4), 2u);
  EXPECT_EQ(grid.CategoryOf(99), 2u) << "past the end: the last";
}

TEST(EmojiKeyboardGridTest, AnEmptyCategoryHasNoColumns) {
  const EmojiKeyboardGrid grid({Category("a", 2), Category("b", 0), Category("c", 1)});
  EXPECT_EQ(grid.ColumnCount(), 2u);
  EXPECT_EQ(grid.FirstColumn(1), 1u);
  EXPECT_EQ(grid.FirstColumn(2), 1u);
  EXPECT_EQ(grid.CategoryOf(1), 2u);
  EXPECT_EQ(EmojiKeyboardGrid().ColumnCount(), 0u);
  EXPECT_EQ(EmojiKeyboardGrid().CategoryOf(0), 0u);
}

} // namespace
} // namespace pp::dude::view
