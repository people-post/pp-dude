#pragma once

#include "view/ContextMenuHost.h"

#include <functional>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::view {

/** A device's sheet on phones: its title and actions (no actions: no sheet). */
struct OwnDeviceSheet {
  std::string title;
  std::vector<ContextMenuAction> actions;
};

/** What Me → Security → Your devices lets the user do; its owner implements it. Indexes are the shown rows'. */
struct OwnDevicesActions {
  std::function<void()> start_new_list;
  std::function<void(int device)> remove;
  std::function<void(int device)> make_main;
  std::function<void(int device)> rename;
  /** Phones: what the device's sheet holds; the model opens it under the tap. */
  std::function<OwnDeviceSheet(int device)> device_sheet;
};

/**
 * Me → Security → Your devices as the settings model shows it: the account's devices, the main one first. Its owner
 * changes state() and calls Changed(). UI thread.
 */
class OwnDevicesModel {
public:
  struct Row {
    std::string peer_id;
    std::string name;
    bool is_this_device = false;
    bool is_main = false;
    bool can_manage = false;
  };
  struct State {
    std::vector<Row> rows;
    /** Whether the section shows (a list or a signed-out device; not while messaging is down). */
    bool shown = false;
    bool signed_out = false;
    /** Some listed device is not this one (the phone's "Other devices" block has rows, or says there are none). */
    bool has_others = false;
    /** Shown, and this device is not the main one: it neither adds nor removes devices. */
    bool not_main = false;
    /** On a linked device whose main device has a name: "The main device is “…”. Manage devices there."; else empty. */
    std::string main_note;
    /** No list here: being got back from our relays ("Getting your device list…"), or not found there. */
    bool list_getting = false;
    bool list_missing = false;
  };

  explicit OwnDevicesModel(OwnDevicesActions actions);

  /** Its fields and events in the settings model. */
  void Bind(ui::DataModelConstructor& ctor);
  State& state() { return state_; }
  /** state() changed: the page shows it. */
  void Changed();

private:
  OwnDevicesActions actions_;
  State state_;
};

} // namespace pp::dude::view
