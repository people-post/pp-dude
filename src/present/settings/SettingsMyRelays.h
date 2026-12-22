#pragma once

#include "present/settings/SettingsCommands.h"
#include "present/settings/SettingsPortsViews.h"
#include "view/settings/MyRelaysModel.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "common/Error.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Me → My relays (multi-relay R3, MR006, MR008): the relays of ours, preferred first, each with its registration and
 * reachability, or that it is not used (it does not match its link; MyRelaysViewFor decides; this renders), and Copy
 * link (its relay link, on every device). On the main device: Add relay… (a relay link field, its problem shown under
 * it), Make preferred, Remove… (asks first), and how contacts deliver to us (first relay / every relay, NR009); the
 * org's origin's mismatch on any device. A node's link or claim code in the field goes to Me → Nodes (node-screens
 * ND002). It fills MyRelaysModel; the ports are the controller's, read when used. UI thread (the list is read and
 * changed on a worker).
 */
class SettingsMyRelays {
public:
  /** `node_text`: hands a node's link or claim code to Nodes' add page; false when it was not taken. */
  SettingsMyRelays(const SettingsCommands& commands, const ShellFeedbackPorts& feedback,
                   std::function<void(const Error&)> report_failure,
                   std::function<bool(const std::string& text)> node_text);
  ~SettingsMyRelays();

  /** What the settings model binds. */
  MyRelaysModel& model() { return model_; }
  /** Reads the list again and shows it (and follows its changes from now on). */
  void Refresh();

private:
  void Show(Roe<MyRelaysView> listed);
  void Watch();
  void StartAdd();
  void CancelAdd();
  void Add();
  /** One Add on a worker. */
  void AddNow(const std::string& typed);
  /** Add relay…'s Scan: a relay link from a QR code goes into the field and is added as a pasted one. */
  void ScanLink();
  void MakePreferred(int index);
  void Remove(int index);
  /** The relay's link to the clipboard, and says so. */
  void CopyLink(int index);
  void SetDelivery(const std::string& mode);
  /** Runs `change` for the relay `origin` names on a worker (none while one runs); then the list again and `done`. */
  void Change(const std::string& origin, std::function<Roe<void>(const std::string& origin)> change,
              const std::string& done);
  const MyRelayRowView* RowAt(int index) const;

  const SettingsCommands& commands_;
  const ShellFeedbackPorts& feedback_;
  std::function<void(const Error&)> report_failure_;
  std::function<bool(const std::string& text)> node_text_;

  MyRelaysView view_;
  MyRelaysModel model_;
  bool watching_ = false;
  /** Bumped per read: only the latest read's answer is shown. */
  uint64_t refresh_count_ = 0;
  /** Cleared when this goes: a change notice after it does nothing. */
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

} // namespace pp::dude::present
