// The emoji keyboard's delete key takes off what a reader sees as one character.
#include "view/TextErase.h"

#include <gtest/gtest.h>

namespace pp::dude::view {
namespace {

TEST(TextEraseTest, TakesOffOneLetterOrOneWholeEmoji) {
  EXPECT_EQ(WithoutLastCharacter(""), "");
  EXPECT_EQ(WithoutLastCharacter("ab"), "a");
  EXPECT_EQ(WithoutLastCharacter("\xE4\xBD\xA0\xE5\xA5\xBD"), "\xE4\xBD\xA0"); // 你好 -> 你
  EXPECT_EQ(WithoutLastCharacter("a\xF0\x9F\x98\x80"), "a");                   // a😀
  // A thumbs up with a skin tone, a heart with its variation selector.
  EXPECT_EQ(WithoutLastCharacter("a\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD"), "a");
  EXPECT_EQ(WithoutLastCharacter("a\xE2\x9D\xA4\xEF\xB8\x8F"), "a");
  // A family (people joined by ZWJ) and two flags (one goes at a time).
  EXPECT_EQ(WithoutLastCharacter("a\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7"), "a");
  EXPECT_EQ(WithoutLastCharacter("\xF0\x9F\x87\xA8\xF0\x9F\x87\xB3\xF0\x9F\x87\xBA\xF0\x9F\x87\xB8"),
            "\xF0\x9F\x87\xA8\xF0\x9F\x87\xB3");
}

} // namespace
} // namespace pp::dude::view
