#pragma once

#include "present/settings/SettingsCommands.h"
#include "present/settings/SettingsPortsViews.h"
#include "view/settings/NodeRelaysModel.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "common/Error.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Me → My relays, Your nodes (own-node-screens on1, node-relay NR4): one card per node relay — whose it is, its
 * registration and reach in words, on ours the people invited — and how contacts deliver to us (first relay / every
 * relay). On the main device: Remove… (asks first), Revoke… on an invitee (asks first, and whether their waiting mail
 * goes too), the delivery choice. NodeRelaysViewFor decides; NodeRelaysModel shows it. A node is added by My relays' own Add field
 * (SettingsMyRelays routes a node's link here: ON003). Its fields are the settings model's. UI thread (the list is read
 * and changed on a worker).
 */
class SettingsNodeRelays {
public:
  /** `refresh`: reads both of My relays' lists again (after a change here). */
  SettingsNodeRelays(const SettingsCommands& commands, const ShellFeedbackPorts& feedback,
                     std::function<void(const Error&)> report_failure, std::function<void()> refresh);
  ~SettingsNodeRelays();

  /** Its fields and events in the settings model. */
  NodeRelaysModel& model() { return model_; }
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

  const SettingsCommands& commands_;
  const ShellFeedbackPorts& feedback_;
  std::function<void(const Error&)> report_failure_;
  std::function<void()> refresh_;

  NodeRelaysView view_;
  bool busy_ = false;
  NodeRelaysModel model_;
  /** Cleared when this goes: an answer after it does nothing. */
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

} // namespace pp::dude::present
