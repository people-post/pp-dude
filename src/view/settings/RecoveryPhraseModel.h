#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::view {

/** What Me → Security's recovery phrase block lets the user do; its owner implements it. */
struct RecoveryPhraseActions {
  /** "Show recovery phrase": the owner asks for the PIN, then calls ShowCovered. */
  std::function<void()> show;
  /** The one tap on the covered grid: the owner calls Reveal. */
  std::function<void()> reveal;
  std::function<void()> hide;
};

/**
 * Me → Security's recovery phrase as the settings model shows it: 24 numbered cards, covered until one tap, inline
 * (desktop) or on a page of its own (phones). The words are held here unbound until the reveal, and every copy is
 * zero-filled when the phrase goes. UI thread.
 */
class RecoveryPhraseModel {
public:
  explicit RecoveryPhraseModel(RecoveryPhraseActions actions);
  ~RecoveryPhraseModel();
  RecoveryPhraseModel(const RecoveryPhraseModel&) = delete;
  RecoveryPhraseModel& operator=(const RecoveryPhraseModel&) = delete;

  /** Its fields and events in the settings model. */
  void Bind(ui::DataModelConstructor& ctor);
  /**
   * The page opens covered: numbered cards with no word bound, the words of `phrase` (space-separated) held here. The
   * grid goes on the phone's page with `own_page`, inline otherwise. False (nothing shown) when `phrase` has no word.
   */
  bool ShowCovered(std::string_view phrase, bool own_page);
  /** The words come into the view; false when there was nothing covered to reveal. */
  bool Reveal();
  /** The words leave the view (wiped), with the page. */
  void Hide();
  bool shown() const { return shown_; }
  bool revealed() const { return revealed_; }
  /** Tests: the words held, not bound, until the reveal. */
  size_t held_count() const { return secret_.size(); }
  /** Tests: the words bound into the view now, in order (empty while the grid is covered). */
  std::vector<std::string> bound_words() const;

private:
  /** One numbered word of the phrase, as the grid shows it. */
  struct Word {
    int n = 0;
    std::string word;
  };
  /**
   * One slot while the phrase is shown inline (desktop), none otherwise: the inline block's grid is mounted by it
   * (data-for), and the phone's page grid by `page_` the other way round, so the words are bound in one place only.
   */
  struct Slot {
    int n = 1;
  };

  void ClearSecret();
  void ClearWords();
  void DirtyAll();

  RecoveryPhraseActions actions_;
  std::vector<Word> words_;
  std::vector<Slot> inline_;
  std::vector<Slot> page_;
  std::vector<std::string> secret_;
  bool shown_ = false;
  bool revealed_ = false;
};

} // namespace pp::dude::view
