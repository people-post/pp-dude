#include "view/pin/PhraseCells.h"

#include "view/pin/RecoveryWordList.h"

#include <algorithm>
#include "view/types/Names.h"

namespace pp::dude::view {

namespace {

constexpr std::string_view kFullWidthSpace = "\xE3\x80\x80"; // U+3000
constexpr std::string_view kFullWidthComma = "\xEF\xBC\x8C"; // U+FF0C

/** The length of the separator at the start of `s` (0: none): space, tab, line breaks, comma, and the two full-width ones. */
size_t SeparatorLength(std::string_view s) {
  if (s.empty()) {
    return 0;
  }
  const char c = s.front();
  if (c == ' ' || c == ',' || c == '\t' || c == '\n' || c == '\r') {
    return 1;
  }
  if (s.substr(0, kFullWidthSpace.size()) == kFullWidthSpace) {
    return kFullWidthSpace.size();
  }
  if (s.substr(0, kFullWidthComma.size()) == kFullWidthComma) {
    return kFullWidthComma.size();
  }
  return 0;
}

bool InRange(const int index) {
  return index >= 0 && index < kPhraseCellCount;
}

} // namespace

std::pair<std::vector<std::string>, bool> PhraseCells::Split(const std::string_view raw) {
  std::vector<std::string> words;
  std::string current;
  bool separator_after = false;
  size_t i = 0;
  while (i < raw.size()) {
    if (const size_t n = SeparatorLength(raw.substr(i)); n > 0) {
      if (!current.empty()) {
        words.push_back(std::move(current));
        current.clear();
      }
      separator_after = !words.empty();
      i += n;
      continue;
    }
    char c = raw[i];
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
    current.push_back(c);
    separator_after = false;
    ++i;
  }
  if (!current.empty()) {
    words.push_back(std::move(current));
  }
  return {std::move(words), separator_after};
}

void PhraseCells::Mark(const int index) {
  const std::string& word = text_[static_cast<size_t>(index)];
  bad_[static_cast<size_t>(index)] = !word.empty() && !IsRecoveryWord(word);
}

PhraseCells::Result PhraseCells::Fill(const int first, const std::vector<std::string>& words) {
  int last = first;
  for (size_t w = 0; w < words.size() && InRange(first + static_cast<int>(w)); ++w) {
    last = first + static_cast<int>(w);
    text_[static_cast<size_t>(last)] = words[w];
    Mark(last);
  }
  return Result{std::min(last + 1, kPhraseCellCount - 1)};
}

PhraseCells::Result PhraseCells::OnInput(const int index, const std::string_view raw) {
  if (!InRange(index)) {
    return {};
  }
  auto [words, separator_after] = Split(raw);
  const size_t i = static_cast<size_t>(index);
  if (words.empty()) {
    text_[i].clear();
    bad_[i] = false;
    return {};
  }
  if (words.size() > 1) {
    return Fill(index, words);
  }
  text_[i] = words.front();
  if (separator_after) {
    Mark(index);
    return Result{std::min(index + 1, kPhraseCellCount - 1)};
  }
  if (bad_[i] && IsRecoveryWord(text_[i])) {
    bad_[i] = false; // fixed: the mark goes at once
  }
  return {};
}

PhraseCells::Result PhraseCells::OnEnter(const int index) {
  if (!InRange(index) || text_[static_cast<size_t>(index)].empty()) {
    return {};
  }
  Mark(index);
  return Result{std::min(index + 1, kPhraseCellCount - 1)};
}

PhraseCells::Result PhraseCells::OnBackspaceKey(const int index) {
  if (!InRange(index)) {
    return {};
  }
  // The key task runs before the field's deletion reaches OnInput (the listener on the key runs first and its task is
  // queued first), so the model still holds the text as it was before the key: empty means the key had nothing to delete.
  if (!text_[static_cast<size_t>(index)].empty() || index == 0) {
    return {};
  }
  return Result{index - 1};
}

void PhraseCells::OnBlur(const int index) {
  if (InRange(index)) {
    Mark(index);
  }
}

PhraseCells::Result PhraseCells::Paste(const std::string_view clipboard, const int first) {
  const auto words = Split(clipboard).first;
  if (words.empty() || !InRange(first)) {
    return {};
  }
  return Fill(first, words);
}

bool PhraseCells::HasSeveralWords(const std::string_view text) {
  return Split(text).first.size() > 1;
}

PhraseCells::Check PhraseCells::Validate() {
  Check check;
  check.ok = true;
  for (int i = 0; i < kPhraseCellCount; ++i) {
    const std::string& word = text_[static_cast<size_t>(i)];
    const bool empty = word.empty();
    const bool bad = empty || !IsRecoveryWord(word);
    bad_[static_cast<size_t>(i)] = bad;
    if (bad && check.ok) {
      check.ok = false;
      check.first_problem = i;
      check.first_is_empty = empty;
    }
  }
  return check;
}

std::string PhraseCells::Phrase() const {
  std::string phrase;
  for (const std::string& word : text_) {
    if (word.empty()) {
      return {};
    }
    if (!phrase.empty()) {
      phrase.push_back(' ');
    }
    phrase += word;
  }
  return phrase;
}

void PhraseCells::Clear() {
  for (std::string& word : text_) {
    // Overwrite before dropping: the words are secrets.
    std::fill(word.begin(), word.end(), '\0');
    word.clear();
  }
  bad_.fill(false);
}

bool PhraseCells::AnyText() const {
  return std::any_of(text_.begin(), text_.end(), [](const std::string& word) { return !word.empty(); });
}

} // namespace pp::dude::view
