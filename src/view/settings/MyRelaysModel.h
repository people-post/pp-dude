#pragma once

#include <functional>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::view {

/** What Me → My relays lets the user do; its owner implements it. Indexes are the shown rows'. */
struct MyRelaysActions {
  std::function<void()> start_add;
  std::function<void()> cancel_add;
  /** Add relay…'s Add, with what the field holds (State::draft). */
  std::function<void()> add;
  std::function<void()> scan_link;
  std::function<void(int relay)> make_preferred;
  std::function<void(int relay)> remove;
  std::function<void(int relay)> copy_link;
  /** How contacts deliver to us (NR009): `first` or `all`. */
  std::function<void(const std::string& mode)> set_delivery;
};

/**
 * Me → My relays as the settings model shows it: the relays of ours and the Add relay… field. Its owner changes
 * state() and calls Changed(); the field's text comes back in State::draft. UI thread.
 */
class MyRelaysModel {
public:
  struct Row {
    std::string origin;
    std::string label;
    std::string state;
    std::string state_kind;
    std::string reach;
    bool reach_failed = false;
    bool preferred = false;
    bool can_make_preferred = false;
    bool can_remove = false;
    /** Copy link: it has a relay link to give (MR008). */
    bool has_link = false;
  };
  struct State {
    std::vector<Row> rows;
    bool shown = false;
    bool editable = false;
    /** Room for another relay. */
    bool can_add = false;
    /** The org's origin's line when its identity answer does not match (MR008); empty otherwise. */
    std::string org_identity_mismatch;
    /** The origin field is open. */
    bool adding = false;
    /** Add relay… can scan a relay link (a camera scan is bound). */
    bool can_scan = false;
    /** A change is under way (the buttons wait). */
    bool busy = false;
    std::string draft;
    std::string add_error;
    /** Contacts deliver to every relay (`all`), else to the first that takes it (NR009). */
    bool delivery_all = false;
    /** The choice changes here (the main device); elsewhere it shows. */
    bool can_change_delivery = false;
  };

  explicit MyRelaysModel(MyRelaysActions actions);

  /** Its fields and events in the settings model. */
  void Bind(ui::DataModelConstructor& ctor);
  State& state() { return state_; }
  const State& state() const { return state_; }
  /** state() changed: the page shows it. */
  void Changed();

private:
  MyRelaysActions actions_;
  State state_;
  /** State::delivery_all as the page names it: `first` or `all`. */
  std::string delivery_ = "first";
};

} // namespace pp::dude::view
