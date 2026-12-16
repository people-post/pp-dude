#pragma once

#include "present/settings/SettingsSectionHandler.h"
#include "present/types/Names.h"

#include <string>

namespace pp::dude::config {
class SessionStore;
} // namespace pp::dude::config

namespace pp::dude::present {

/** Writes the close choice ("ask" / "background" / "quit") to machine.json (other settings kept) and the snapshot. */
Roe<void> SaveCloseAction(SessionStore& store, const std::string& action);

std::string CloseActionDisplayLabel(const std::string& action);

class AboutSettingsSection final : public SettingsSectionHandler {
public:
  const char* Id() const override;
  SettingsSectionListItem ListItem() const override;
  SettingsFlushMode FlushMode() const override;
  bool IsWritable() const override;

  void SyncFromSession(const BootstrapResult& bootstrap, SettingsUiState& state) override;
  bool IsPersisted(const SettingsUiState& state, const BootstrapResult& bootstrap) const override;
  Roe<void> Flush(SettingsUiState& state, SessionStore& store) override;
  void ResetToDefaults(SettingsUiState& state, const SessionStore& store) override;
};

} // namespace pp::dude::present
