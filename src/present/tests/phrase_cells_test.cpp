// The recovery-phrase entry page's rules without any UI: the word list, and the 24 cells (what a separator, a paste,
// Backspace, a blur and Continue do). The words here are test data from the public list, never a real account's.
#include "view/pin/PhraseCells.h"
#include "view/pin/RecoveryWordList.h"

#include "core/crypto/RecoveryPhrase.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

// "abandon ability able ..." : the first 24 list words, cell 1..24.
std::string FirstWords(const int n) {
  std::string phrase;
  for (int i = 0; i < n; ++i) {
    phrase += (i == 0 ? "" : " ");
    phrase += kRecoveryWordList[static_cast<size_t>(i)];
  }
  return phrase;
}

// --- the word list -----------------------------------------------------------------------------------------------------

TEST(RecoveryWordListTest, HasExactly2048SortedUniqueWords) {
  EXPECT_EQ(kRecoveryWordList.size(), 2048u);
  EXPECT_TRUE(std::is_sorted(kRecoveryWordList.begin(), kRecoveryWordList.end()));
  EXPECT_EQ(std::set<std::string_view>(kRecoveryWordList.begin(), kRecoveryWordList.end()).size(), 2048u);
  EXPECT_EQ(kRecoveryWordList.front(), "abandon");
  EXPECT_EQ(kRecoveryWordList.back(), "zoo");
}

TEST(RecoveryWordListTest, IsRecoveryWordAcceptsListWordsOnly) {
  EXPECT_TRUE(IsRecoveryWord("abandon"));
  EXPECT_TRUE(IsRecoveryWord("zoo"));
  EXPECT_FALSE(IsRecoveryWord(""));
  EXPECT_FALSE(IsRecoveryWord("Abandon"));
  EXPECT_FALSE(IsRecoveryWord("abando"));
  EXPECT_FALSE(IsRecoveryWord("zoos"));
  EXPECT_FALSE(IsRecoveryWord("zzz"));
}

// Entropy from a fixed-seed generator (no runtime randomness), a hard-coded number of rounds: every phrase the core
// encodes decodes again and every word of it passes IsRecoveryWord; by the end all 2048 words have been seen, so the
// core's list and ours cannot differ by even one word.
TEST(RecoveryWordListTest, EveryWordTheCoreEncodesPassesAndAllWordsAreSeen) {
  constexpr int kRounds = 2000;
  uint64_t state = 0x9E3779B97F4A7C15ull; // SplitMix64, fixed seed
  const auto next = [&state]() {
    uint64_t z = (state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
  };
  std::set<std::string> seen;
  for (int round = 0; round < kRounds; ++round) {
    pp::core::ByteVector seed;
    for (size_t i = 0; i < pp::core::kRecoverySeedBytes; i += 8) {
      const uint64_t word = next();
      for (size_t b = 0; b < 8; ++b) {
        seed.push_back(static_cast<uint8_t>(word >> (8 * b)));
      }
    }
    auto phrase = pp::core::EncodeRecoveryPhrase(seed);
    ASSERT_TRUE(phrase);
    const std::string text = phrase->Reveal();
    ASSERT_TRUE(pp::core::DecodeRecoveryPhrase(*phrase)) << "round " << round;
    std::istringstream words(text);
    std::string word;
    int count = 0;
    while (words >> word) {
      ASSERT_TRUE(IsRecoveryWord(word)) << "round " << round;
      seen.insert(word);
      ++count;
    }
    ASSERT_EQ(count, 24);
  }
  EXPECT_EQ(seen.size(), 2048u) << "the rounds did not reach every word";
}

// --- the cells -------------------------------------------------------------------------------------------------------

TEST(PhraseCellsTest, TypingAWordWithoutASeparatorStaysPut) {
  PhraseCells cells;
  const auto result = cells.OnInput(0, "aban");
  EXPECT_EQ(result.focus, -1);
  EXPECT_EQ(cells.Text(0), "aban");
  EXPECT_FALSE(cells.IsBad(0)) << "not marked while it is being typed";
}

TEST(PhraseCellsTest, EverySeparatorEndsTheCellAndMovesOn) {
  const std::vector<std::string> separators = {" ", "\xE3\x80\x80" /* ideographic space */, ",",
                                               "\xEF\xBC\x8C" /* ， */, "\n"};
  for (const std::string& separator : separators) {
    PhraseCells cells;
    const auto result = cells.OnInput(3, "ability" + separator);
    EXPECT_EQ(result.focus, 4) << "separator bytes: " << separator.size();
    EXPECT_EQ(cells.Text(3), "ability");
    EXPECT_FALSE(cells.IsBad(3));
  }
}

TEST(PhraseCellsTest, EnterEndsAFilledCellAndAnEmptyOneStays) {
  PhraseCells cells;
  cells.OnInput(0, "able");
  EXPECT_EQ(cells.OnEnter(0).focus, 1);
  EXPECT_EQ(cells.OnEnter(1).focus, -1) << "nothing in cell 2 to end";
}

TEST(PhraseCellsTest, TheLastCellKeepsTheFocus) {
  PhraseCells cells;
  EXPECT_EQ(cells.OnInput(23, "zoo ").focus, 23);
  EXPECT_EQ(cells.Text(23), "zoo");
}

TEST(PhraseCellsTest, LettersAreLowerCased) {
  PhraseCells cells;
  cells.OnInput(1, "AbOut ");
  EXPECT_EQ(cells.Text(1), "about");
  EXPECT_FALSE(cells.IsBad(1));
}

TEST(PhraseCellsTest, AFreshSeparatorInAnEmptyCellDoesNothing) {
  PhraseCells cells;
  EXPECT_EQ(cells.OnInput(5, " ").focus, -1);
  EXPECT_TRUE(cells.Text(5).empty());
}

TEST(PhraseCellsTest, BackspaceInAnEmptyCellGoesToThePreviousOne) {
  PhraseCells cells;
  EXPECT_EQ(cells.OnBackspaceKey(4).focus, 3);
  EXPECT_EQ(cells.OnBackspaceKey(0).focus, -1) << "nothing before the first cell";
}

TEST(PhraseCellsTest, BackspaceThatEmptiesACellDoesNotAlsoLeaveIt) {
  // The key task runs first (model: "a"), then the field's deletion reaches OnInput (model: "").
  PhraseCells cells;
  cells.OnInput(4, "a");
  EXPECT_EQ(cells.OnBackspaceKey(4).focus, -1);
  cells.OnInput(4, "");
  EXPECT_EQ(cells.OnBackspaceKey(4).focus, 3) << "the next Backspace, in the empty cell";
}

TEST(PhraseCellsTest, PastingTwentyFourWordsFillsEveryCell) {
  PhraseCells cells;
  cells.Paste(FirstWords(24));
  for (int i = 0; i < 24; ++i) {
    EXPECT_EQ(cells.Text(i), kRecoveryWordList[static_cast<size_t>(i)]) << i;
    EXPECT_FALSE(cells.IsBad(i));
  }
  EXPECT_EQ(cells.Phrase(), FirstWords(24));
}

TEST(PhraseCellsTest, APasteFromACellFillsFromThereAndKeepsEveryOtherCell) {
  PhraseCells cells;
  cells.OnInput(0, "zoo ");
  cells.OnInput(9, "ab");
  const auto result = cells.Paste("able\nabout\tabove", 4);
  EXPECT_EQ(cells.Text(0), "zoo");
  EXPECT_EQ(cells.Text(3), "");
  EXPECT_EQ(cells.Text(4), "able");
  EXPECT_EQ(cells.Text(5), "about");
  EXPECT_EQ(cells.Text(6), "above");
  EXPECT_EQ(cells.Text(9), "ab") << "a paste never clears a cell it does not write";
  EXPECT_EQ(result.focus, 7);
}

TEST(PhraseCellsTest, APastePastTheLastCellDropsTheRestAndAnEmptyOneDoesNothing) {
  PhraseCells cells;
  cells.Paste("able about above", 22);
  EXPECT_EQ(cells.Text(22), "able");
  EXPECT_EQ(cells.Text(23), "about");
  EXPECT_FALSE(cells.Paste(" \n ", 3).focus >= 0);
  EXPECT_EQ(cells.Text(3), "");
}

TEST(PhraseCellsTest, SeveralWordsMeansTwoOrMoreWhateverSeparatesThem) {
  EXPECT_TRUE(PhraseCells::HasSeveralWords("able\nabout"));
  EXPECT_TRUE(PhraseCells::HasSeveralWords("able\tabout"));
  EXPECT_TRUE(PhraseCells::HasSeveralWords("able,about"));
  EXPECT_FALSE(PhraseCells::HasSeveralWords("able"));
  EXPECT_FALSE(PhraseCells::HasSeveralWords("able\n"));
  EXPECT_FALSE(PhraseCells::HasSeveralWords(""));
}

TEST(PhraseCellsTest, ThreeWordsArrivingAtCellFiveFillCellsFiveToSeven) {
  PhraseCells cells;
  const auto result = cells.OnInput(4, "Zoo  zone,zero");
  EXPECT_EQ(cells.Text(3), "");
  EXPECT_EQ(cells.Text(4), "zoo");
  EXPECT_EQ(cells.Text(5), "zone");
  EXPECT_EQ(cells.Text(6), "zero");
  EXPECT_EQ(cells.Text(7), "");
  EXPECT_EQ(result.focus, 7) << "the next free cell";
}

TEST(PhraseCellsTest, WordsBeyondTheLastCellAreDropped) {
  PhraseCells cells;
  cells.OnInput(22, "zoo zone zero zebra");
  EXPECT_EQ(cells.Text(22), "zoo");
  EXPECT_EQ(cells.Text(23), "zone");
  EXPECT_EQ(cells.Phrase(), "") << "the other cells are still empty";
}

TEST(PhraseCellsTest, TheButtonPasteStartsAtTheFirstCellWhateverHadFocus) {
  PhraseCells cells;
  cells.OnInput(9, "zoo");
  cells.Paste("able about");
  EXPECT_EQ(cells.Text(0), "able");
  EXPECT_EQ(cells.Text(1), "about");
  EXPECT_EQ(cells.Text(9), "zoo") << "cells the paste does not reach are left";
}

TEST(PhraseCellsTest, AWordNotOnTheListIsRedWhenFocusLeavesAndFixedAtOnce) {
  PhraseCells cells;
  cells.OnInput(2, "abandonn");
  EXPECT_FALSE(cells.IsBad(2)) << "still typing";
  cells.OnBlur(2);
  EXPECT_TRUE(cells.IsBad(2));
  cells.OnInput(2, "abandon");
  EXPECT_FALSE(cells.IsBad(2)) << "the mark goes the moment the word is right";
  cells.OnInput(2, "abandonx");
  cells.OnBlur(2);
  EXPECT_TRUE(cells.IsBad(2));
}

TEST(PhraseCellsTest, AnEmptyCellIsNotRedOnBlur) {
  PhraseCells cells;
  cells.OnBlur(7);
  EXPECT_FALSE(cells.IsBad(7));
}

TEST(PhraseCellsTest, APasteMarksItsBadWordsRed) {
  PhraseCells cells;
  cells.Paste("abandon abandonn able");
  EXPECT_FALSE(cells.IsBad(0));
  EXPECT_TRUE(cells.IsBad(1));
  EXPECT_FALSE(cells.IsBad(2));
}

TEST(PhraseCellsTest, ContinueWithGapsAndBadWordsMarksAllAndPointsAtTheFirst) {
  PhraseCells cells;
  cells.Paste("abandon abandonn able"); // cell 2 is bad, cells 4..24 are empty
  const auto check = cells.Validate();
  EXPECT_FALSE(check.ok);
  EXPECT_EQ(check.first_problem, 1);
  EXPECT_FALSE(check.first_is_empty) << "\"Word 2 is not a recovery word\"";
  EXPECT_TRUE(cells.IsBad(1));
  for (int i = 3; i < 24; ++i) {
    EXPECT_TRUE(cells.IsBad(i)) << i << ": empty cells are marked too";
  }
  EXPECT_FALSE(cells.IsBad(0));
  EXPECT_EQ(cells.Phrase(), "");
}

TEST(PhraseCellsTest, ContinueOnAnEmptyFirstCellSaysMissing) {
  PhraseCells cells;
  const auto check = cells.Validate();
  EXPECT_FALSE(check.ok);
  EXPECT_EQ(check.first_problem, 0);
  EXPECT_TRUE(check.first_is_empty);
}

TEST(PhraseCellsTest, ContinueWithTwentyFourListWordsSubmitsThemLowerCaseOneSpaceApart) {
  PhraseCells cells;
  std::string typed;
  for (int i = 0; i < 24; ++i) {
    typed += (i == 0 ? "" : ",  ");
    typed += "ABOUT";
  }
  cells.Paste(typed);
  const auto check = cells.Validate();
  EXPECT_TRUE(check.ok);
  std::string expected;
  for (int i = 0; i < 24; ++i) {
    expected += (i == 0 ? "" : " ");
    expected += "about";
  }
  EXPECT_EQ(cells.Phrase(), expected);
}

TEST(PhraseCellsTest, ClearEmptiesEveryCellAndMark) {
  PhraseCells cells;
  cells.Paste("abandon abandonn");
  ASSERT_TRUE(cells.AnyText());
  cells.Clear();
  EXPECT_FALSE(cells.AnyText());
  EXPECT_FALSE(cells.IsBad(1));
}

} // namespace
} // namespace pp::dude::present
