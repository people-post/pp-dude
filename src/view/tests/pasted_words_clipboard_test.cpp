// The recovery phrase's pasted words leave the clipboard after a restore goes through. Where the system keeps a change
// count (iOS), the clipboard is not read for that: a read there asks the person again.
#include "view/shell/PastedWordsClipboard.h"

#include <gtest/gtest.h>
#include <ui/base/SystemInterface.h>

#include <optional>
#include <string>
#include "view/types/Names.h"

namespace pp::dude::view {
namespace {

class FakeClipboard : public ui::SystemInterface {
public:
  double GetElapsedTime() override { return 0.0; }
  void GetClipboardText(ui::String& text) override {
    ++reads;
    text = held;
  }
  void SetClipboardText(const ui::String& text) override {
    ++writes;
    held = std::string(text.c_str(), text.size());
  }
  std::string held;
  int reads = 0;
  int writes = 0;
};

constexpr const char* kWords = "abandon ability able about above absent absorb abstract";

TEST(PastedWordsClipboardTest, WithACountThatHasNotMovedTheWordsGoWithoutARead) {
  FakeClipboard clipboard;
  clipboard.held = kWords;
  const std::optional<PastedClipboardMark> mark = MarkPastedClipboard(7, kWords, 7);
  ASSERT_TRUE(mark.has_value());
  ClearClipboardIfStillPasted(clipboard, mark, 7, kWords);
  EXPECT_EQ(clipboard.reads, 0);
  EXPECT_EQ(clipboard.writes, 1);
  EXPECT_EQ(clipboard.held, "");
}

TEST(PastedWordsClipboardTest, WithACountThatMovedTheClipboardIsLeftUnread) {
  FakeClipboard clipboard;
  clipboard.held = "something copied later";
  const std::optional<PastedClipboardMark> mark = MarkPastedClipboard(7, kWords, 7);
  ClearClipboardIfStillPasted(clipboard, mark, 8, kWords);
  EXPECT_EQ(clipboard.reads, 0);
  EXPECT_EQ(clipboard.writes, 0);
  EXPECT_EQ(clipboard.held, "something copied later");
}

TEST(PastedWordsClipboardTest, WithACountButNoMarkTheClipboardIsLeftUnread) {
  FakeClipboard clipboard;
  clipboard.held = kWords;
  ClearClipboardIfStillPasted(clipboard, std::nullopt, 7, kWords);
  EXPECT_EQ(clipboard.reads, 0);
  EXPECT_EQ(clipboard.writes, 0);
  EXPECT_EQ(clipboard.held, kWords);
}

TEST(PastedWordsClipboardTest, AMarkForOtherTextLeavesTheClipboard) {
  // The button read other text at that count (a paste the cells did not take): the count says nothing about these words.
  FakeClipboard clipboard;
  clipboard.held = "other text";
  const std::optional<PastedClipboardMark> mark = MarkPastedClipboard(7, "other text", 7);
  ClearClipboardIfStillPasted(clipboard, mark, 7, kWords);
  EXPECT_EQ(clipboard.reads, 0);
  EXPECT_EQ(clipboard.writes, 0);
  EXPECT_EQ(clipboard.held, "other text");
}

TEST(PastedWordsClipboardTest, ACopyDuringTheReadMakesNoMark) {
  EXPECT_FALSE(MarkPastedClipboard(7, kWords, 8).has_value());
  EXPECT_FALSE(MarkPastedClipboard(std::nullopt, kWords, std::nullopt).has_value());
}

TEST(PastedWordsClipboardTest, AReadMarksTheTextItReadAtTheCountAroundIt) {
  FakeClipboard clipboard;
  clipboard.held = kWords;
  long count = 7;
  const MarkedClipboardText read = ReadClipboardMarked(clipboard, [&count]() -> std::optional<long> { return count; });
  EXPECT_EQ(read.text, kWords);
  EXPECT_EQ(clipboard.reads, 1);
  ASSERT_TRUE(read.mark.has_value());
  ClearClipboardIfStillPasted(clipboard, read.mark, count, kWords);
  EXPECT_EQ(clipboard.reads, 1) << "the clear reads nothing";
  EXPECT_EQ(clipboard.held, "");
}

TEST(PastedWordsClipboardTest, ACountThatMovesDuringTheReadLeavesNoMark) {
  FakeClipboard clipboard;
  clipboard.held = kWords;
  long count = 7;
  const MarkedClipboardText read =
      ReadClipboardMarked(clipboard, [&count]() -> std::optional<long> { return count++; });
  EXPECT_EQ(read.text, kWords);
  EXPECT_FALSE(read.mark.has_value());
  const MarkedClipboardText no_count =
      ReadClipboardMarked(clipboard, []() -> std::optional<long> { return std::nullopt; });
  EXPECT_EQ(no_count.text, kWords);
  EXPECT_FALSE(no_count.mark.has_value());
}

TEST(PastedWordsClipboardTest, WithNoCountTheClipboardIsReadAndCompared) {
  FakeClipboard same;
  same.held = kWords;
  ClearClipboardIfStillPasted(same, std::nullopt, std::nullopt, kWords);
  EXPECT_EQ(same.reads, 1);
  EXPECT_EQ(same.held, "");

  FakeClipboard other;
  other.held = "something copied later";
  ClearClipboardIfStillPasted(other, std::nullopt, std::nullopt, kWords);
  EXPECT_EQ(other.reads, 1);
  EXPECT_EQ(other.writes, 0);
  EXPECT_EQ(other.held, "something copied later");
}

TEST(PastedWordsClipboardTest, NoWordsTouchNothing) {
  FakeClipboard clipboard;
  clipboard.held = "";
  ClearClipboardIfStillPasted(clipboard, MarkPastedClipboard(7, "", 7), 7, "");
  ClearClipboardIfStillPasted(clipboard, std::nullopt, std::nullopt, "");
  EXPECT_EQ(clipboard.reads, 0);
  EXPECT_EQ(clipboard.writes, 0);
}

} // namespace
} // namespace pp::dude::view
