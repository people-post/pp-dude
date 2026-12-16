#pragma once

#include <ui/base/Types.h>

#include <functional>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::view {

/** What Me → My relays, Your nodes lets the user do; its owner implements it. Indexes are the shown rows'. */
struct NodeRelaysActions {
  std::function<void(int relay)> remove;
  /** `first` or `all`. */
  std::function<void(const std::string& mode)> set_delivery;
  std::function<void(int relay, int invitee)> revoke;
};

/**
 * Me → My relays, Your nodes as the settings model shows it: one card per node relay, its invitees, and how contacts
 * deliver to us. Its owner fills it. UI thread.
 */
class NodeRelaysModel {
public:
  struct Invitee {
    ui::String text;
    bool can_revoke = false;
  };
  struct Row {
    ui::String label;
    ui::String state;
    ui::String state_kind;
    ui::String reach;
    bool reach_failed = false;
    bool can_remove = false;
    std::vector<Invitee> invitees;
  };
  /** What a reading of the list shows. */
  struct Shown {
    /** The list was read (messaging is up). */
    bool shown = false;
    std::vector<Row> rows;
    bool delivery_all = false;
    /** The main device: the choice is offered (elsewhere it only shows). */
    bool can_change_delivery = false;
    /** The account's node key has no backup (no recovery phrase, ON008): Your nodes says so. */
    bool key_without_backup = false;
  };

  explicit NodeRelaysModel(NodeRelaysActions actions);

  /** Its fields and events in the settings model. */
  void Bind(ui::DataModelConstructor& ctor);
  void Show(Shown shown);
  /** A change is under way (the buttons wait). */
  void SetBusy(bool busy);

private:
  void DirtyAll();

  NodeRelaysActions actions_;
  std::vector<Row> rows_;
  bool shown_ = false;
  /** `first` or `all`. */
  ui::String delivery_ = "first";
  bool can_change_delivery_ = false;
  bool busy_ = false;
  bool key_without_backup_ = false;
};

} // namespace pp::dude::view
