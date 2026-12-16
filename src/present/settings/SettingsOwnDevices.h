#pragma once

#include "present/settings/SettingsCommands.h"
#include "present/settings/SettingsPortsViews.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "view/settings/OwnDevicesModel.h"
#include "common/Error.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Me → Security → Your devices (M021 d4): the account's devices, the main one first, each with its name. Any device
 * renames itself; on the main device each other device can be renamed, taken off the account or made the main one
 * (the last two ask first); elsewhere the others only show. It fills OwnDevicesModel. The ports are the controller's,
 * read when used.
 *
 * UI thread (the list is read and changed on a worker).
 */
class SettingsOwnDevices {
public:
  SettingsOwnDevices(const SettingsCommands& commands, const ShellFeedbackPorts& feedback,
                     std::function<void(const Error&)> report_failure);
  ~SettingsOwnDevices();
  SettingsOwnDevices(const SettingsOwnDevices&) = delete;
  SettingsOwnDevices& operator=(const SettingsOwnDevices&) = delete;

  /** What the settings model binds. */
  OwnDevicesModel& model() { return model_; }
  /** Reads the list again and shows it. */
  void Refresh();
  /** Shows a list that was read already (Refresh's answer). */
  void Show(Roe<OwnDevicesView> listed);
  /** The sheet's actions for the device at `index` (none unless it can be managed): rename, make main, remove
   *  (danger), cancel. Make main and remove run the same Remove / MakeMain as the desktop buttons' events, which
   *  ask first. */
  std::vector<ContextMenuAction> DeviceActions(int index);
  /** The rename dialog for the device at `index` (this one, or — on the main device — another; a note for others). */
  void Rename(int index);

  /**
   * "Start a new device list…" (only while no list of ours was found on our relays): asks first — it signs the
   * account's other devices out — then starts it on a worker.
   */
  void StartNewList();

private:
  /** Reads the list again whenever it, or where getting it back stands, changes (set again at every read). */
  void Watch();
  void Remove(int index);
  void MakeMain(int index);
  void RenameById(const std::string& peer_id);
  /** By identity (the device's peer id), looked up again when the action runs and when the confirm is answered. */
  void RemoveById(const std::string& peer_id);
  void MakeMainById(const std::string& peer_id);
  /** Phones: the sheet of the actions for the device at `index` (Remove / MakeMain ask first). */
  OwnDeviceSheet DeviceSheet(int index);
  /** Asks (the message names the device), then runs `change` for `peer_id` on a worker; then the list again and
   *  `done`. A device gone from the list or no longer manageable: a note, nothing else. */
  void ConfirmChange(const std::string& peer_id, const std::string& title, const char* message_key,
                     const std::string& ok_label, std::function<Roe<void>(const std::string& peer_id)> change,
                     const std::string& done, bool destructive = false);
  const OwnDeviceView* ManageableAt(int index) const;
  /** This device or a manageable one: the devices this device may rename. */
  const OwnDeviceView* RenameableById(const std::string& peer_id) const;
  const OwnDeviceView* ManageableById(const std::string& peer_id) const;

  const SettingsCommands& commands_;
  const ShellFeedbackPorts& feedback_;
  std::function<void(const Error&)> report_failure_;

  OwnDevicesView view_;
  OwnDevicesModel model_;
  /** Bumped per read: only the latest read's answer is shown. */
  uint64_t refresh_count_ = 0;
  bool watching_ = false;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

} // namespace pp::dude::present
