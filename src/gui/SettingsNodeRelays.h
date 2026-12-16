#pragma once

#include "present/settings/SettingsCommands.h"
#include "present/settings/SettingsPortsViews.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "common/Error.h"

#include <ui/base/Types.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "common/PbrCompat.h"

namespace ui {
class DataModelConstructor;
}

namespace pbr {

/**
 * Me → My relays, Your nodes (own-node-screens on1, node-relay NR4): one card per node relay — whose it is, its
 * registration and reach in words, on ours the people invited — and how contacts deliver to us (first relay / every
 * relay). On the main device: Remove… (asks first), Revoke… on an invitee (asks first, and whether their waiting mail
 * goes too), the delivery choice. NodeRelaysViewFor decides; this renders. A node is added by My relays' own Add field
 * (SettingsMyRelays routes a node's link here: ON003). Its fields are the settings model's. UI thread (the list is read
 * and changed on a worker).
 */
class SettingsNodeRelays {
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

  /** `refresh`: reads both of My relays' lists again (after a change here). */
  SettingsNodeRelays(const SettingsCommands& commands, const ShellFeedbackPorts& feedback,
                     std::function<void(const Error&)> report_failure, std::function<void()> refresh);
  ~SettingsNodeRelays();

  /** Its fields and events in the settings model. */
  void Bind(ui::DataModelConstructor& ctor);
  /** Shows the list as read (My relays reads it with its own, on one worker task; an error: messaging is not up). */
  void Show(Roe<NodeRelaysView> listed);
  /** Room for another node relay, on the main device (as last shown). */
  bool CanAdd() const { return view_.can_add; }

private:
  void Remove(int index);
  void SetDelivery(const std::string& mode);
  void Revoke(int relay_index, int invitee_index);
  /** Runs `change` on a worker (none while one runs); then the list again and `done`, or why not. */
  void Change(std::function<Roe<void>()> change, const std::string& done);
  const NodeRelayRowView* RowAt(int index) const;
  void DirtyAll();

  const SettingsCommands& commands_;
  const ShellFeedbackPorts& feedback_;
  std::function<void(const Error&)> report_failure_;
  std::function<void()> refresh_;

  NodeRelaysView view_;
  std::vector<Row> rows_;
  /** The list was read (messaging is up). */
  bool shown_ = false;
  /** `first` or `all`. */
  ui::String delivery_ = "first";
  /** The main device: the choice is offered (elsewhere it only shows). */
  bool can_change_delivery_ = false;
  /** A change is under way (the buttons wait). */
  bool busy_ = false;
  /** The account's node key has no backup (no recovery phrase, ON008): Your nodes says so. */
  bool key_without_backup_ = false;
  /** Cleared when this goes: an answer after it does nothing. */
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

} // namespace pbr
