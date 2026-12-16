#pragma once

#include <functional>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::view {

/** What Me → Storage → Library lets the user do; its owner implements it. Indexes are the shown rows'. */
struct CasLibraryActions {
  std::function<void(const std::string& filter)> set_filter;
  std::function<void(int item)> share_publicly;
  std::function<void(int item)> unpublish;
  std::function<void(int item)> copy_tip;
  std::function<void()> fetch_tip;
};

/**
 * Me → Storage → Library as the settings model shows it: the content this device keeps, by filter. Its owner changes
 * state() and calls Changed(). UI thread.
 */
class CasLibraryModel {
public:
  struct Row {
    std::string content_id_hex;
    std::string title;
    std::string detail;
    std::string realm_label;
    std::string pin_label;
    bool can_share_publicly = false;
    bool can_unpublish = false;
    bool can_copy_tip = false;
  };
  struct State {
    std::vector<Row> rows;
    std::string empty_label;
  };

  explicit CasLibraryModel(CasLibraryActions actions);

  /** Its fields and events in the settings model. */
  void Bind(ui::DataModelConstructor& ctor);
  State& state() { return state_; }
  /** state() changed: the page shows it. */
  void Changed();

private:
  CasLibraryActions actions_;
  State state_;
};

} // namespace pp::dude::view
