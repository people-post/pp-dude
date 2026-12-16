#include "view/settings/RecoveryPhraseModel.h"

#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

#include <algorithm>
#include <utility>

namespace pp::dude::view {

namespace {

constexpr size_t kWordCount = 24;

/** Zero-fills `text` through a volatile pointer, so the stores are not dropped before the string goes away. */
void WipeText(std::string& text) {
  volatile char* bytes = text.data();
  for (size_t i = 0; i < text.size(); ++i) {
    bytes[i] = 0;
  }
}

} // namespace

RecoveryPhraseModel::RecoveryPhraseModel(RecoveryPhraseActions actions) : actions_(std::move(actions)) {}

RecoveryPhraseModel::~RecoveryPhraseModel() {
  ClearWords();
  ClearSecret();
}

void RecoveryPhraseModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto word = ctor.RegisterStruct<Word>()) {
    word.RegisterMember("n", &Word::n);
    word.RegisterMember("word", &Word::word);
  }
  ctor.RegisterArray<std::vector<Word>>();
  if (auto slot = ctor.RegisterStruct<Slot>()) {
    slot.RegisterMember("n", &Slot::n);
  }
  ctor.RegisterArray<std::vector<Slot>>();
  ctor.Bind("recovery_inline", &inline_);
  ctor.Bind("recovery_page", &page_);
  ctor.Bind("recovery_words", &words_);
  ctor.Bind("recovery_shown", &shown_);
  ctor.Bind("recovery_revealed", &revealed_);
  const auto call = [](const std::function<void()>& action) {
    return DataEvent<>([&action]() {
      if (action) {
        action();
      }
    });
  };
  ctor.BindEventCallback("reveal_recovery_phrase", call(actions_.reveal));
  ctor.BindEventCallback("show_recovery_phrase", call(actions_.show));
  ctor.BindEventCallback("hide_recovery_phrase", call(actions_.hide));
}

bool RecoveryPhraseModel::ShowCovered(const std::string_view phrase, const bool own_page) {
  ClearWords();
  ClearSecret();
  words_.reserve(kWordCount);
  secret_.reserve(kWordCount);
  revealed_ = false;
  // Split straight from the caller's secret: no second full copy of the phrase.
  for (size_t at = 0; at < phrase.size();) {
    const size_t end = std::min(phrase.find(' ', at), phrase.size());
    if (end > at) {
      words_.push_back({.n = static_cast<int>(words_.size()) + 1, .word = {}});
      secret_.emplace_back(phrase.substr(at, end - at));
    }
    at = end + 1;
  }
  shown_ = !words_.empty();
  inline_.clear();
  page_.clear();
  if (shown_) {
    (own_page ? page_ : inline_).push_back({});
  }
  DirtyAll();
  return shown_;
}

bool RecoveryPhraseModel::Reveal() {
  if (!shown_ || revealed_ || secret_.size() != words_.size()) {
    return false;
  }
  for (size_t i = 0; i < words_.size(); ++i) {
    words_[i].word = secret_[i]; // the words come into the view here
  }
  ClearSecret();
  revealed_ = true;
  DirtyAll();
  return true;
}

void RecoveryPhraseModel::Hide() {
  ClearWords(); // the words leave the view here, with the page
  ClearSecret();
  inline_.clear();
  page_.clear();
  revealed_ = false;
  shown_ = false;
  DirtyAll();
}

std::vector<std::string> RecoveryPhraseModel::bound_words() const {
  std::vector<std::string> words;
  for (const Word& word : words_) {
    words.push_back(word.word);
  }
  return words;
}

void RecoveryPhraseModel::ClearSecret() {
  for (std::string& word : secret_) {
    WipeText(word);
  }
  secret_.clear();
}

void RecoveryPhraseModel::ClearWords() {
  for (Word& entry : words_) {
    WipeText(entry.word);
  }
  words_.clear();
}

void RecoveryPhraseModel::DirtyAll() {
  DataModelHost& model = DataModelHost::Instance();
  model.Dirty("settings", "recovery_words");
  model.Dirty("settings", "recovery_shown");
  model.Dirty("settings", "recovery_inline");
  model.Dirty("settings", "recovery_page");
  model.Dirty("settings", "recovery_revealed");
}

} // namespace pp::dude::view
